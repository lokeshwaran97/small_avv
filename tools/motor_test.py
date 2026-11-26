#!/usr/bin/env python3
"""Send a motor command to the ESP32 and print what comes back. Ctrl+C stops.

  python3 motor_test.py /dev/ttyUSB0                   # motors off, watch encoders
  python3 motor_test.py /dev/ttyUSB0 --pwm 120 120     # raw PWM (-255..255)
  python3 motor_test.py /dev/ttyUSB0 --vel 4 4         # speed control, rad/s
"""
import argparse
import time

import serial


def main():
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('port')
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--pwm', nargs=2, type=float, metavar=('LEFT', 'RIGHT'))
    mode.add_argument('--vel', nargs=2, type=float, metavar=('LEFT', 'RIGHT'))
    args = parser.parse_args()

    if args.vel:
        command = 'v {} {}\n'.format(*args.vel)
    else:
        command = 'o {} {}\n'.format(*(args.pwm or (0, 0)))

    with serial.Serial(args.port, 115200, timeout=0.1) as esp:
        time.sleep(2)  # the ESP32 may reset when the port opens
        esp.reset_input_buffer()
        print('   left pos  right pos   left vel  right vel')
        last_print = 0.0
        try:
            while True:
                esp.write(command.encode())  # repeated, or the ESP32 stops
                parts = esp.readline().decode(errors='ignore').split()
                if len(parts) == 5 and parts[0] == 's' and time.time() - last_print > 0.2:
                    last_print = time.time()
                    print(' '.join(f'{value:>10}' for value in parts[1:]))
        except KeyboardInterrupt:
            pass
        finally:
            esp.write(b'o 0 0\n')
            esp.flush()


if __name__ == '__main__':
    main()
