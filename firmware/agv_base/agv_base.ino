/*
 * AGV base firmware: ESP32 + L298N + 2 encoder motors, plain text over USB serial.
 * 115200 baud, one message per line.
 *
 *   to ESP32:   v <left> <right>     target wheel velocity, rad/s (speed control)
 *               o <left> <right>     raw PWM -255..255, no speed control (calibration)
 *   from ESP32: s <left pos> <right pos> <left vel> <right vel>    rad, rad/s, 50 Hz
 *
 * The motors stop if no command arrives for 500 ms.
 * Arduino IDE: board "ESP32 Dev Module". No extra libraries.
 */

// ===================== PINS (from small_agv.kicad_sch) =====================
const int ENA = 25, IN1 = 26, IN2 = 27;      // left motor
const int ENB = 13, IN3 = 32, IN4 = 33;      // right motor
const int ENC_L_A = 34, ENC_L_B = 35;        // left encoder  (external pull-ups)
const int ENC_R_A = 18, ENC_R_B = 19;        // right encoder (external pull-ups)

// ===================== SETTINGS: MEASURE AND TUNE =====================
// Encoder counts for ONE wheel turn, counting all 4 edges. PLACEHOLDER: measure it.
const float TICKS_PER_REV = 1320.0f;

// Set so that a positive command drives that wheel forward ...
const bool LEFT_MOTOR_INVERT  = false;
const bool RIGHT_MOTOR_INVERT = true;
// ... and so that forward motion makes that wheel's position increase.
const bool LEFT_ENC_INVERT  = false;
const bool RIGHT_ENC_INVERT = true;

const float MAX_WHEEL_VEL = 12.0f;   // rad/s at PWM 255. PLACEHOLDER: measure it.
const int   MIN_PWM = 60;            // PWM at which the wheels just start turning
const float KP = 6.0f;               // PWM per rad/s of error
const float KI = 20.0f;              // PWM per rad of accumulated error

const uint32_t CONTROL_PERIOD_MS = 20;   // 50 Hz
const uint32_t CMD_TIMEOUT_MS = 500;     // stop if commands stop arriving

// ===================== TYPES =====================
// Must stay above the first function: the Arduino IDE inserts function
// declarations there, and some of them use Wheel.
struct Wheel {
  int en, inA, inB;
  bool motorInvert, encInvert;
  float target, velocity, integral;
  int32_t lastTicks;
  float position;
  int rawPwm;
};

// ===================== ENCODERS =====================
volatile int32_t ticksLeft = 0;
volatile int32_t ticksRight = 0;
volatile uint8_t prevLeft = 0;
volatile uint8_t prevRight = 0;

// index = (previous AB << 2) | current AB
static const DRAM_ATTR int8_t QUAD[16] = {0, -1, 1, 0, 1, 0, 0, -1,
                                          -1, 0, 0, 1, 0, 1, -1, 0};

void IRAM_ATTR isrLeft() {
  uint8_t now = (digitalRead(ENC_L_A) << 1) | digitalRead(ENC_L_B);
  ticksLeft += QUAD[(prevLeft << 2) | now];
  prevLeft = now;
}

void IRAM_ATTR isrRight() {
  uint8_t now = (digitalRead(ENC_R_A) << 1) | digitalRead(ENC_R_B);
  ticksRight += QUAD[(prevRight << 2) | now];
  prevRight = now;
}

// ===================== MOTORS =====================
Wheel leftWheel  = {ENA, IN1, IN2, LEFT_MOTOR_INVERT,  LEFT_ENC_INVERT,  0, 0, 0, 0, 0, 0};
Wheel rightWheel = {ENB, IN3, IN4, RIGHT_MOTOR_INVERT, RIGHT_ENC_INVERT, 0, 0, 0, 0, 0, 0};

bool openLoop = false;   // true after an "o" command

// pwm: -255 (full reverse) .. 255 (full forward)
void driveMotor(const Wheel &w, int pwm) {
  if (w.motorInvert) pwm = -pwm;
  digitalWrite(w.inA, pwm > 0 ? HIGH : LOW);
  digitalWrite(w.inB, pwm < 0 ? HIGH : LOW);
  analogWrite(w.en, abs(pwm));
}

void updateWheel(Wheel &w, int32_t ticks, float dt) {
  int32_t delta = ticks - w.lastTicks;
  w.lastTicks = ticks;
  if (w.encInvert) delta = -delta;

  float angle = delta * (2.0f * PI / TICKS_PER_REV);
  w.position += angle;
  w.velocity = 0.5f * w.velocity + 0.5f * (angle / dt);   // light filtering

  if (openLoop) {
    w.integral = 0;
    driveMotor(w, w.rawPwm);
    return;
  }

  if (fabsf(w.target) < 0.01f) {
    w.integral = 0;
    driveMotor(w, 0);
    return;
  }

  float error = w.target - w.velocity;
  w.integral = constrain(w.integral + error * dt, -100.0f / KI, 100.0f / KI);

  // feed-forward (with dead band) + PI correction
  float ff = (w.target > 0 ? MIN_PWM : -MIN_PWM)
             + w.target * (255 - MIN_PWM) / MAX_WHEEL_VEL;
  float out = ff + KP * error + KI * w.integral;
  driveMotor(w, (int)constrain(out, -255.0f, 255.0f));
}

// ===================== SERIAL =====================
uint32_t lastCmdMs = 0;
char line[48];
size_t lineLen = 0;
bool lineTooLong = false;

void stopWheels() {
  openLoop = false;
  leftWheel.target = rightWheel.target = 0;
  leftWheel.rawPwm = rightWheel.rawPwm = 0;
}

void handleLine(const char *text) {
  char type;
  float l, r;
  int used = 0;
  if (sscanf(text, " %c %f %f %n", &type, &l, &r, &used) != 3 || text[used] != '\0') return;
  if (!isfinite(l) || !isfinite(r)) return;

  if (type == 'v') {
    openLoop = false;
    leftWheel.target  = constrain(l, -MAX_WHEEL_VEL, MAX_WHEEL_VEL);
    rightWheel.target = constrain(r, -MAX_WHEEL_VEL, MAX_WHEEL_VEL);
  } else if (type == 'o') {
    openLoop = true;
    leftWheel.rawPwm  = (int)constrain(l, -255.0f, 255.0f);
    rightWheel.rawPwm = (int)constrain(r, -255.0f, 255.0f);
  } else {
    return;
  }
  lastCmdMs = millis();
}

void readSerial() {
  while (Serial.available() > 0) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      line[lineLen] = '\0';
      if (lineLen > 0 && !lineTooLong) handleLine(line);
      lineLen = 0;
      lineTooLong = false;
    } else if (lineLen < sizeof(line) - 1) {
      line[lineLen++] = c;
    } else {
      lineTooLong = true;
    }
  }
}

// ===================== MAIN =====================
void setup() {
  const int outputs[] = {ENA, IN1, IN2, ENB, IN3, IN4};
  for (int pin : outputs) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);
  }

  pinMode(ENC_L_A, INPUT);
  pinMode(ENC_L_B, INPUT);
  pinMode(ENC_R_A, INPUT);
  pinMode(ENC_R_B, INPUT);
  prevLeft = (digitalRead(ENC_L_A) << 1) | digitalRead(ENC_L_B);
  prevRight = (digitalRead(ENC_R_A) << 1) | digitalRead(ENC_R_B);
  attachInterrupt(digitalPinToInterrupt(ENC_L_A), isrLeft, CHANGE);
  attachInterrupt(digitalPinToInterrupt(ENC_L_B), isrLeft, CHANGE);
  attachInterrupt(digitalPinToInterrupt(ENC_R_A), isrRight, CHANGE);
  attachInterrupt(digitalPinToInterrupt(ENC_R_B), isrRight, CHANGE);

  Serial.begin(115200);
}

void loop() {
  static uint32_t lastControlMs = 0;

  readSerial();

  uint32_t now = millis();
  if (now - lastControlMs < CONTROL_PERIOD_MS) return;
  float dt = (now - lastControlMs) / 1000.0f;
  lastControlMs = now;

  // safety stop
  if (now - lastCmdMs > CMD_TIMEOUT_MS) stopWheels();

  noInterrupts();
  int32_t l = ticksLeft;
  int32_t r = ticksRight;
  interrupts();
  updateWheel(leftWheel, l, dt);
  updateWheel(rightWheel, r, dt);

  Serial.printf("s %.4f %.4f %.3f %.3f\n", leftWheel.position, rightWheel.position,
                leftWheel.velocity, rightWheel.velocity);
}
