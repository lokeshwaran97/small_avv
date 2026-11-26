#!/usr/bin/env bash
# Start / stop the robot bringup on the Raspberry Pi from this PC, over SSH.
# The bringup runs inside a tmux session called "agv" on the Pi, so it keeps
# running if the SSH connection drops.
#
#   robot_ctl.sh <user@pi-address> start|stop|status|logs|shell
#
# Settings (environment variables):
#   PI_WS        workspace folder on the Pi        (default: ~/small_agv)
#   ESP32_PORT   ESP32 serial port on the Pi       (default: /dev/ttyUSB0)
#   LIDAR_PORT   lidar serial port on the Pi       (default: /dev/ttyUSB1)
#   ROS_DOMAIN_ID                                  (default: 10)
# Use the /dev/serial/by-path/... names for the ports (see the README).
#
# Needs on the Pi: tmux (sudo apt install tmux), the workspace built, and
# agv_pc/scripts/robot_link.bash copied with src/.
set -eo pipefail

HOST="$1"; CMD="${2:-status}"
if [ -z "$HOST" ]; then
  sed -n '2,15p' "$0"; exit 1
fi
PI_WS="${PI_WS:-~/small_agv}"
ESP32_PORT="${ESP32_PORT:-/dev/ttyUSB0}"
LIDAR_PORT="${LIDAR_PORT:-/dev/ttyUSB1}"
DOMAIN="${ROS_DOMAIN_ID:-10}"
PI_ADDR="${HOST#*@}"

# IP address this PC uses to reach the Pi (the Pi needs it for DDS discovery)
PC_IP="$(ip -4 route get "$(getent ahostsv4 "$PI_ADDR" | awk 'NR==1{print $1}')" | sed -n 's/.* src \([0-9.]*\).*/\1/p' | head -1)"

case "$CMD" in
  start)
    echo "PC address seen by the Pi: $PC_IP"
    ssh "$HOST" "tmux has-session -t agv 2>/dev/null && { echo 'already running (use stop first)'; exit 1; }
      tmux new-session -d -s agv \"bash -lc 'source /opt/ros/jazzy/setup.bash; source $PI_WS/install/setup.bash; \
        export ROS_DOMAIN_ID=$DOMAIN; source $PI_WS/src/agv_pc/scripts/robot_link.bash $PC_IP; \
        ros2 launch agv_control robot.launch.py esp32_port:=$ESP32_PORT lidar:=true lidar_port:=$LIDAR_PORT; \
        echo exited; sleep 600'\"
      echo started"
    ;;
  stop)   ssh "$HOST" "tmux kill-session -t agv && echo stopped || echo 'not running'" ;;
  status) ssh "$HOST" "tmux has-session -t agv 2>/dev/null && echo running || echo 'not running'" ;;
  logs)   ssh "$HOST" "tmux capture-pane -p -t agv -S -80" ;;
  shell)  ssh -t "$HOST" "tmux attach -t agv" ;;
  *) echo "unknown command: $CMD" >&2; exit 1 ;;
esac
