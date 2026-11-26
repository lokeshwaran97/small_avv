#!/usr/bin/env bash
# Sets up the YDLIDAR driver and builds this workspace (e.g. on a Raspberry Pi).
# Needs: Ubuntu 24.04 with ROS 2 Jazzy already installed, and internet access.
# Run as your normal user (it asks for sudo when needed):
#
#   bash setup_lidar.sh          # on the Raspberry Pi (robot): drivers + control only
#   bash setup_lidar.sh pc       # on the PC: also Nav2, SLAM Toolbox, RViz, link tools
set -eo pipefail

ROLE="${1:-robot}"
case "$ROLE" in
  robot|pc) ;;
  *) echo "usage: bash setup_lidar.sh [robot|pc]" >&2; exit 1 ;;
esac

WS="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROS_SETUP=/opt/ros/jazzy/setup.bash

# Vendor versions this project was set up with
SDK_COMMIT=e008f32
DRIVER_COMMIT=fea86b6   # "humble" branch

if [ ! -f "$ROS_SETUP" ]; then
  echo "ROS 2 Jazzy not found at $ROS_SETUP. Install it first." >&2
  exit 1
fi
if [ ! -f "$WS/src/agv_lidar/package.xml" ]; then
  echo "src/agv_lidar is missing. Copy the project's src/ folder next to this script." >&2
  exit 1
fi

echo "== 1/5 Installing system packages (role: $ROLE)"
sudo apt update
sudo apt install -y git cmake build-essential \
  python3-colcon-common-extensions \
  ros-jazzy-xacro \
  ros-jazzy-robot-state-publisher \
  ros-jazzy-joint-state-publisher \
  ros-jazzy-joint-state-publisher-gui \
  ros-jazzy-rviz2 \
  ros-jazzy-ros2-control \
  ros-jazzy-ros2-controllers \
  ros-jazzy-teleop-twist-keyboard \
  python3-serial \
  ros-jazzy-rmw-cyclonedds-cpp \
  chrony \
  tmux

if [ "$ROLE" = pc ]; then
  # Navigation, mapping and visualisation (PC only; too heavy to be needed on the Pi)
  sudo apt install -y \
    ros-jazzy-navigation2 \
    ros-jazzy-nav2-bringup \
    ros-jazzy-nav2-map-server \
    ros-jazzy-nav2-amcl \
    ros-jazzy-nav2-regulated-pure-pursuit-controller \
    ros-jazzy-nav2-navfn-planner \
    ros-jazzy-nav2-smoother \
    ros-jazzy-nav2-velocity-smoother \
    ros-jazzy-slam-toolbox \
    ros-jazzy-tf2-tools \
    ros-jazzy-nav2-rviz-plugins \
    openssh-client
fi

echo "== 2/5 Downloading YDLIDAR sources (skipped if already there)"
mkdir -p "$WS/src/third_party"
cd "$WS/src/third_party"
if [ ! -d YDLidar-SDK ]; then
  git clone https://github.com/YDLIDAR/YDLidar-SDK.git
  git -C YDLidar-SDK checkout -q "$SDK_COMMIT"
fi
if [ ! -d ydlidar_ros2_driver ]; then
  git clone -b humble https://github.com/YDLIDAR/ydlidar_ros2_driver.git
  git -C ydlidar_ros2_driver checkout -q "$DRIVER_COMMIT"
fi

echo "== 3/5 Making the driver build after the SDK"
DRIVER_XML=ydlidar_ros2_driver/package.xml
if ! grep -q '<depend>ydlidar_sdk</depend>' "$DRIVER_XML"; then
  sed -i 's|<buildtool_depend>ament_cmake</buildtool_depend>|&\n\n  <depend>ydlidar_sdk</depend>|' "$DRIVER_XML"
fi

# The SDK config leaves its library folder empty, so the linker cannot find it
DRIVER_CMAKE=ydlidar_ros2_driver/CMakeLists.txt
if ! grep -qF 'link_directories(${ydlidar_sdk_DIR}/../..)' "$DRIVER_CMAKE"; then
  sed -i 's|^link_directories(${YDLIDAR_SDK_LIBRARY_DIRS})|&\nlink_directories(${ydlidar_sdk_DIR}/../..)|' "$DRIVER_CMAKE"
fi

echo "== 4/5 Giving $USER access to the serial port"
sudo usermod -aG dialout "$USER"

echo "== 5/5 Building the workspace"
cd "$WS"
source "$ROS_SETUP"
if [ "$ROLE" = pc ]; then
  SKIP=()
else
  # PC-only packages are not built on the robot
  SKIP=(--packages-skip agv_pc agv_nav2)
fi
# One package at a time, so a Raspberry Pi does not run out of memory
MAKEFLAGS="-j2" colcon build --symlink-install --executor sequential "${SKIP[@]}"

echo
echo "Done. Log out and back in (or reboot) so the serial port permission takes effect."
echo "Then:"
echo "  cd $WS"
echo "  source $ROS_SETUP && source install/setup.bash"
if [ "$ROLE" = pc ]; then
  echo "  source install/agv_pc/share/agv_pc/scripts/robot_link.bash <pi-ip>"
  echo "  ros2 launch agv_pc pc_link.launch.py"
  echo "  ros2 launch agv_nav2 mapping.launch.py"
else
  echo "  source src/agv_pc/scripts/robot_link.bash <pc-ip>"
  echo "  ros2 launch agv_control robot.launch.py lidar:=true"
fi
