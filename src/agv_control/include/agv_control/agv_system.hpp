#ifndef AGV_CONTROL__AGV_SYSTEM_HPP_
#define AGV_CONTROL__AGV_SYSTEM_HPP_

#include <array>
#include <chrono>
#include <string>

#include "hardware_interface/system_interface.hpp"
#include "rclcpp/rclcpp.hpp"

namespace agv_control
{

// Talks to the ESP32 over USB serial, one text line per message:
//   to ESP32:   "v <left> <right>"                          target velocity, rad/s
//   from ESP32: "s <left pos> <right pos> <left vel> <right vel>"   rad, rad/s
class AgvSystem : public hardware_interface::SystemInterface
{
public:
  hardware_interface::CallbackReturn on_init(
    const hardware_interface::HardwareComponentInterfaceParams & params) override;
  hardware_interface::CallbackReturn on_activate(
    const rclcpp_lifecycle::State & previous_state) override;
  hardware_interface::CallbackReturn on_deactivate(
    const rclcpp_lifecycle::State & previous_state) override;
  hardware_interface::return_type read(
    const rclcpp::Time & time, const rclcpp::Duration & period) override;
  hardware_interface::return_type write(
    const rclcpp::Time & time, const rclcpp::Duration & period) override;

public:
  ~AgvSystem() override;

private:
  bool openPort();
  void closePort();
  void parseLine(const std::string & line);
  void sendCommand(double left, double right);

  std::array<std::string, 2> joints_;  // left, right
  std::string port_;
  int fd_ = -1;
  std::string rx_buffer_;

  std::array<double, 2> position_{};       // reported to the controller
  std::array<double, 2> velocity_{};
  std::array<double, 2> last_raw_pos_{};   // last position from the ESP32
  bool have_raw_pos_ = false;
  std::chrono::steady_clock::time_point last_state_time_;
  std::chrono::steady_clock::time_point last_open_attempt_;
};

}  // namespace agv_control

#endif  // AGV_CONTROL__AGV_SYSTEM_HPP_
