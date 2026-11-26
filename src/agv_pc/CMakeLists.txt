cmake_minimum_required(VERSION 3.8)
project(agv_pc)

find_package(ament_cmake REQUIRED)

install(DIRECTORY launch
  DESTINATION share/${PROJECT_NAME}
)
install(PROGRAMS
  scripts/cmd_vel_relay.py
  scripts/link_monitor.py
  DESTINATION lib/${PROJECT_NAME}
)
install(PROGRAMS
  scripts/robot_link.bash
  scripts/robot_ctl.sh
  DESTINATION share/${PROJECT_NAME}/scripts
)

ament_package()
