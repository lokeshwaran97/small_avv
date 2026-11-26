#include "agv_control/agv_system.hpp"

#include <fcntl.h>
#include <termios.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "hardware_interface/types/hardware_interface_type_values.hpp"
#include "pluginlib/class_list_macros.hpp"

namespace agv_control
{

using hardware_interface::CallbackReturn;
using hardware_interface::HW_IF_POSITION;
using hardware_interface::HW_IF_VELOCITY;
using hardware_interface::return_type;

namespace
{
constexpr auto kStateTimeout = std::chrono::milliseconds(500);
// A larger change between two messages means the ESP32 rebooted
constexpr double kMaxPositionJump = 10.0;  // rad
constexpr auto kReopenInterval = std::chrono::seconds(1);
constexpr size_t kMaxBuffer = 1024;
}  // namespace

CallbackReturn AgvSystem::on_init(
  const hardware_interface::HardwareComponentInterfaceParams & params)
{
  if (SystemInterface::on_init(params) != CallbackReturn::SUCCESS) {
    return CallbackReturn::ERROR;
  }

  const auto & hw = info_.hardware_parameters;
  if (!hw.count("left_wheel_joint") || !hw.count("right_wheel_joint") ||
    !hw.count("serial_port"))
  {
    RCLCPP_ERROR(
      get_logger(), "left_wheel_joint, right_wheel_joint and serial_port are required");
    return CallbackReturn::ERROR;
  }
  joints_ = {hw.at("left_wheel_joint"), hw.at("right_wheel_joint")};
  port_ = hw.at("serial_port");

  return CallbackReturn::SUCCESS;
}

AgvSystem::~AgvSystem()
{
  closePort();
}

bool AgvSystem::openPort()
{
  last_open_attempt_ = std::chrono::steady_clock::now();
  fd_ = ::open(port_.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK);
  if (fd_ < 0) {
    RCLCPP_ERROR(get_logger(), "Cannot open %s: %s", port_.c_str(), std::strerror(errno));
    return false;
  }

  termios tty{};
  if (tcgetattr(fd_, &tty) != 0) {
    RCLCPP_ERROR(get_logger(), "%s is not a serial port", port_.c_str());
    closePort();
    return false;
  }
  cfmakeraw(&tty);  // 8 data bits, no processing of the bytes
  cfsetispeed(&tty, B115200);
  cfsetospeed(&tty, B115200);
  tty.c_cflag |= CLOCAL | CREAD;
  tty.c_cflag &= ~(CSTOPB | CRTSCTS);
  if (tcsetattr(fd_, TCSANOW, &tty) != 0) {
    RCLCPP_ERROR(get_logger(), "Cannot configure %s", port_.c_str());
    closePort();
    return false;
  }
  tcflush(fd_, TCIOFLUSH);
  rx_buffer_.clear();
  have_raw_pos_ = false;
  return true;
}

void AgvSystem::closePort()
{
  if (fd_ >= 0) {
    ::close(fd_);
    fd_ = -1;
  }
}

CallbackReturn AgvSystem::on_activate(const rclcpp_lifecycle::State &)
{
  position_ = {0.0, 0.0};
  velocity_ = {0.0, 0.0};
  if (!openPort()) {
    return CallbackReturn::ERROR;
  }
  last_state_time_ = std::chrono::steady_clock::now();
  for (const auto & joint : joints_) {
    set_state(joint + "/" + HW_IF_POSITION, 0.0);
    set_state(joint + "/" + HW_IF_VELOCITY, 0.0);
    set_command(joint + "/" + HW_IF_VELOCITY, 0.0);
  }
  return CallbackReturn::SUCCESS;
}

CallbackReturn AgvSystem::on_deactivate(const rclcpp_lifecycle::State &)
{
  sendCommand(0.0, 0.0);
  closePort();
  return CallbackReturn::SUCCESS;
}

void AgvSystem::parseLine(const std::string & line)
{
  double raw[2];
  double vel[2];
  int used = 0;
  // Ignore anything else, such as boot messages or a partial line
  if (std::sscanf(
      line.c_str(), "s %lf %lf %lf %lf %n",
      &raw[0], &raw[1], &vel[0], &vel[1], &used) != 4 ||
    static_cast<size_t>(used) != line.size())
  {
    return;
  }
  for (size_t i = 0; i < 2; ++i) {
    if (!std::isfinite(raw[i]) || !std::isfinite(vel[i])) {
      return;
    }
  }
  for (size_t i = 0; i < 2; ++i) {
    if (have_raw_pos_) {
      const double delta = raw[i] - last_raw_pos_[i];
      if (std::abs(delta) < kMaxPositionJump) {
        position_[i] += delta;
      }
    }
    last_raw_pos_[i] = raw[i];
    velocity_[i] = vel[i];
  }
  have_raw_pos_ = true;
  last_state_time_ = std::chrono::steady_clock::now();
}

return_type AgvSystem::read(const rclcpp::Time &, const rclcpp::Duration &)
{
  const auto now = std::chrono::steady_clock::now();
  if (fd_ < 0 && now - last_open_attempt_ > kReopenInterval) {
    openPort();  // the ESP32 was unplugged
  }

  while (fd_ >= 0) {
    char chunk[256];
    const ssize_t n = ::read(fd_, chunk, sizeof(chunk));
    if (n > 0) {
      rx_buffer_.append(chunk, static_cast<size_t>(n));
      size_t end;
      while ((end = rx_buffer_.find('\n')) != std::string::npos) {
        std::string line = rx_buffer_.substr(0, end);
        rx_buffer_.erase(0, end + 1);
        if (!line.empty() && line.back() == '\r') {
          line.pop_back();
        }
        parseLine(line);
      }
      if (rx_buffer_.size() > kMaxBuffer) {
        rx_buffer_.clear();
      }
    } else if (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) {
      RCLCPP_ERROR(get_logger(), "Serial read failed: %s", std::strerror(errno));
      closePort();
    } else {
      break;  // nothing more to read
    }
  }

  if (now - last_state_time_ > kStateTimeout) {
    velocity_ = {0.0, 0.0};
    RCLCPP_WARN_THROTTLE(
      get_logger(), *get_clock(), 2000,
      "No data from the ESP32 on %s", port_.c_str());
  }

  for (size_t i = 0; i < 2; ++i) {
    set_state(joints_[i] + "/" + HW_IF_POSITION, position_[i]);
    set_state(joints_[i] + "/" + HW_IF_VELOCITY, velocity_[i]);
  }
  return return_type::OK;
}

return_type AgvSystem::write(const rclcpp::Time &, const rclcpp::Duration &)
{
  sendCommand(
    get_command<double>(joints_[0] + "/" + HW_IF_VELOCITY),
    get_command<double>(joints_[1] + "/" + HW_IF_VELOCITY));
  return return_type::OK;
}

void AgvSystem::sendCommand(double left, double right)
{
  if (fd_ < 0) {
    return;
  }
  char line[48];
  const int length = std::snprintf(
    line, sizeof(line), "v %.3f %.3f\n",
    std::isfinite(left) ? left : 0.0, std::isfinite(right) ? right : 0.0);
  if (length <= 0 || length >= static_cast<int>(sizeof(line))) {
    return;
  }
  // A dropped command is replaced by the next one 20 ms later
  if (::write(fd_, line, static_cast<size_t>(length)) < 0 &&
    errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)
  {
    RCLCPP_ERROR(get_logger(), "Serial write failed: %s", std::strerror(errno));
    closePort();
  }
}

}  // namespace agv_control

PLUGINLIB_EXPORT_CLASS(agv_control::AgvSystem, hardware_interface::SystemInterface)
