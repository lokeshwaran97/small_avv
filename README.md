# small_agv

ROS 2 Jazzy workspace for the Loraf differential-drive robot.

## Layout

| Path | Contents |
|---|---|
| `src/agv_description` | Robot model (xacro) and RViz display launch |
| `src/agv_lidar` | YDLIDAR launch file, settings and RViz view |
| `src/agv_control` | ros2_control hardware interface, controllers and launch file |
| `src/agv_pc` | **PC side**: link to the Pi (DDS setup, cmd_vel relay, link monitor, remote start/stop) |
| `src/agv_nav2` | **PC side**: Nav2 + SLAM Toolbox configuration and launch files |
| `firmware/agv_base` | ESP32 motor firmware (USB serial) |
| `tools/motor_test.py` | Test the motors and encoders without ROS |
| `src/third_party` | YDLidar-SDK and ydlidar_ros2_driver (from github.com/YDLIDAR) |
| `setup_lidar.sh` | Installs dependencies and builds the workspace (`robot` on the Pi, `pc` on the PC) |

## Requirements

- Ubuntu 24.04 (64-bit on a Raspberry Pi)
- [ROS 2 Jazzy](https://docs.ros.org/en/jazzy/Installation.html)
- YDLIDAR X2 connected over USB (for other models, see [Lidar settings](#lidar-settings))

## Setup on the Raspberry Pi

1. Copy `src/`, `setup_lidar.sh` and `README.md` to the Pi, for example:

   ```bash
   ssh <user>@<pi-address> mkdir -p small_agv
   scp -r src setup_lidar.sh README.md <user>@<pi-address>:small_agv/
   ```

   Do not copy `build/`, `install/` or `log/`. They are specific to the machine that built them.

2. On the Pi, run the script as your normal user:

   ```bash
   cd ~/small_agv
   bash setup_lidar.sh
   ```

3. Reboot, so the serial port permission takes effect.

## Run the lidar

Plug in the lidar and find its port:

```bash
ls /dev/ttyUSB*
```

Launch on the Pi, without RViz:

```bash
cd ~/small_agv
source /opt/ros/jazzy/setup.bash
source install/setup.bash
ros2 launch agv_lidar lidar.launch.py port:=/dev/ttyUSB0 rviz:=false
```

If the Pi has a desktop and screen, leave out `rviz:=false`.

Check that data is arriving (in a second terminal, after sourcing both files):

```bash
ros2 topic hz /scan
```

## View in RViz from your PC

The PC and Pi must be on the same network and use the same `ROS_DOMAIN_ID` on both machines (any number, for example 10).

On the Pi, set it before launching:

```bash
export ROS_DOMAIN_ID=10
```

On the PC, from the project folder:

```bash
export ROS_DOMAIN_ID=10
source /opt/ros/jazzy/setup.bash
ros2 topic list          # /scan should appear
rviz2 -d src/agv_lidar/rviz/lidar.rviz
```

## View only the robot model

On a machine with a screen:

```bash
ros2 launch agv_description display.launch.py
```

## Lidar settings

Edit `src/agv_lidar/config/ydlidar_x2.yaml`. For another model, take the values from the matching file in `src/third_party/ydlidar_ros2_driver/params/`.

| Symptom | Change |
|---|---|
| Scan rotated | `lidar_yaw` in `src/agv_description/loraf_bot.urdf.xacro`, or `reversion` (180 degrees) |
| Left and right mirrored | `inverted` |
| Cannot open the port | Check the `port` argument, and that `groups` lists `dialout` |
| Driver starts but no data | Check that `baudrate` matches your model |

## Drive the robot (ros2_control)

```
cmd_vel -> diff_drive_controller -> AgvSystem  --USB serial-->  ESP32 -> L298N -> motors
odom/TF <- diff_drive_controller <- AgvSystem  <--USB serial--  ESP32 <- encoders
```

### Serial protocol (115200 baud, one message per line)

| Direction | Message | Meaning |
|---|---|---|
| to ESP32 | `v <left> <right>` | Target wheel velocity, rad/s |
| to ESP32 | `o <left> <right>` | Raw PWM, -255 to 255, no speed control |
| from ESP32 | `s <lpos> <rpos> <lvel> <rvel>` | Wheel position (rad) and velocity (rad/s), 50 Hz |

The motors stop if no command arrives for 500 ms.

### 1. Flash the ESP32

Open `firmware/agv_base/agv_base.ino` in the Arduino IDE, select **ESP32 Dev Module**, and upload. No extra libraries are needed.

### 2. Install the ROS packages and build

```bash
sudo apt install ros-jazzy-ros2-control ros-jazzy-ros2-controllers ros-jazzy-teleop-twist-keyboard python3-serial
colcon build --symlink-install
```

### 3. Serial ports

The ESP32 and the lidar may both use a CP2102 adapter with the same serial number, so `/dev/ttyUSB0` and `/dev/ttyUSB1` can swap. Use the fixed per-socket names:

```bash
ls -l /dev/serial/by-path/
```

### 4. Start the controllers

Close the Arduino Serial Monitor and the test script first.

```bash
ros2 launch agv_control robot.launch.py esp32_port:=<ESP32 port>
# with the lidar:
ros2 launch agv_control robot.launch.py esp32_port:=<ESP32 port> lidar:=true lidar_port:=<lidar port>
```

### 5. Drive with the keyboard

```bash
ros2 run teleop_twist_keyboard teleop_twist_keyboard --ros-args \
  -p stamped:=true -p frame_id:=base_footprint \
  -p speed:=0.15 -p turn:=0.8 \
  -r cmd_vel:=/diff_drive_controller/cmd_vel
```

Holding a key keeps the robot moving; it stops 0.5 s after the last message.

In RViz, set the fixed frame to `odom` to watch the robot move.

## Calibrate (wheels off the ground)

Settings are at the top of the firmware; upload again after changing them. Do the steps in order.

1. **Encoder counts.** Run `python3 tools/motor_test.py <ESP32 port>` (PWM 0, motors off). Turn one wheel forward exactly 10 turns by hand. New value = `TICKS_PER_REV * (change in position) / 62.83`.
2. **Encoder direction.** Turning a wheel forward must increase its position. Otherwise flip `LEFT_ENC_INVERT` or `RIGHT_ENC_INVERT`.
3. **Motor direction.** Both wheels must turn forward, with positive velocities. Otherwise flip `LEFT_MOTOR_INVERT` or `RIGHT_MOTOR_INVERT`. This runs without speed control, so a wrong flag cannot make a wheel run away.

   ```bash
   python3 tools/motor_test.py <ESP32 port> --pwm 120 120
   ```

4. **Top speed and dead band.** Run with `--pwm 255 255` and set `MAX_WHEEL_VEL` to the lower of the two velocities. Lower the PWM until the wheels barely turn and use that as `MIN_PWM`.
5. **Speed control.** Only after steps 2 and 3 are correct:

   ```bash
   python3 tools/motor_test.py <ESP32 port> --vel 4 4
   ```

   Both velocities should settle near 4.
6. **Distance and turning.** Drive 1 m and rotate 360 degrees; adjust `wheel_radius` and `wheel_separation` in `src/agv_control/config/controllers.yaml` to match odometry.

## Full setup guide: PC and Raspberry Pi over Wi-Fi

Do these in order the first time. Details of the Nav2 part are in the next section.

### A. What you need

| | PC | Raspberry Pi |
|---|---|---|
| OS | Ubuntu 24.04 | Ubuntu Server or Desktop 24.04, **64-bit** |
| ROS | ROS 2 Jazzy | ROS 2 Jazzy (base is enough) |
| Runs | Nav2, SLAM, RViz | motors (ESP32), lidar, odometry, TF |
| Network | same Wi-Fi network as the Pi | same Wi-Fi network as the PC |

Both machines need internet during the install.

### B. Put the Pi on your Wi-Fi

Easiest: in Raspberry Pi Imager, before writing the SD card, open the settings (gear icon) and set the hostname (for example `agvpi`), a user name and password, **Enable SSH**, and your Wi-Fi name and password.

If the Pi is already running with a screen and keyboard, edit the netplan file instead:

```bash
sudo nano /etc/netplan/50-cloud-init.yaml
```

```yaml
network:
  version: 2
  wifis:
    wlan0:
      dhcp4: true
      optional: true
      access-points:
        "YOUR-WIFI-NAME":
          password: "YOUR-WIFI-PASSWORD"
```

```bash
sudo chmod 600 /etc/netplan/50-cloud-init.yaml
sudo netplan apply
hostname -I          # the Pi's IP address, for example 192.168.0.50
```

Use the 2.4 GHz or 5 GHz network that the PC is also on. Do not use a guest network: it usually blocks devices from seeing each other.

**Keep the Pi's IP fixed.** If the IP changes, the link breaks. In your router, reserve an IP for the Pi's MAC address (DHCP reservation), or use the name `agvpi.local` instead of the IP in the commands below.

### C. Check that the PC can reach the Pi

On the PC:

```bash
ping -c 3 <pi-ip>            # or agvpi.local
ssh <user>@<pi-ip>           # log in to the Pi
```

Optional, so you do not type the password each time:

```bash
ssh-keygen                   # press Enter at every question (skip if you already have a key)
ssh-copy-id <user>@<pi-ip>
```

On the PC, find its own IP with `hostname -I` (you need it on the Pi in step G). If `ping` fails, the two are not on the same network, or a firewall is blocking. If the PC runs `ufw`, allow the Pi:

```bash
sudo ufw allow from <pi-ip>
```

### D. Install ROS 2 Jazzy (on both machines, once)

Follow https://docs.ros.org/en/jazzy/Installation/Ubuntu-Install-Debs.html, in short:

```bash
sudo apt update && sudo apt install -y software-properties-common curl
sudo add-apt-repository universe
sudo curl -sSL https://raw.githubusercontent.com/ros/rosdistro/master/ros.key -o /usr/share/keyrings/ros-archive-keyring.gpg
echo "deb [arch=$(dpkg --print-architecture) signed-by=/usr/share/keyrings/ros-archive-keyring.gpg] http://packages.ros.org/ros2/ubuntu $(. /etc/os-release && echo $UBUNTU_CODENAME) main" | sudo tee /etc/apt/sources.list.d/ros2.list > /dev/null
sudo apt update
sudo apt install -y ros-jazzy-desktop     # on the PC
sudo apt install -y ros-jazzy-ros-base    # on the Pi (smaller)
```

### E. Copy the workspace to the Pi

From the PC, in the project folder (do not copy `build/`, `install/` or `log/`):

```bash
ssh <user>@<pi-ip> mkdir -p small_agv
rsync -av --exclude build --exclude install --exclude log src setup_lidar.sh README.md <user>@<pi-ip>:small_agv/
```

Run the same `rsync` again whenever you change files in `src/`.

### F. Install the libraries and build

`setup_lidar.sh` installs everything and builds. It needs internet and asks for your `sudo` password.

| Where | Command | Installs |
|---|---|---|
| Pi | `cd ~/small_agv && bash setup_lidar.sh` | ros2_control, controllers, xacro, robot_state_publisher, YDLIDAR SDK and driver, serial library, CycloneDDS, chrony, tmux. Builds the robot packages only. |
| PC | `cd <project folder> && bash setup_lidar.sh pc` | all of the above, plus Nav2, SLAM Toolbox, RViz, tf tools. Builds everything. |

After the script finishes, **reboot the Pi** (it added you to the `dialout` group for the serial ports). On the PC, log out and in once.

Only on the PC, source the workspace in each new terminal:

```bash
source /opt/ros/jazzy/setup.bash
source ~/Documents/projects/small_agv/install/setup.bash
```

(Use the same two lines on the Pi, with `~/small_agv/install/setup.bash`.)

### G. Connect the two ROS systems

ROS 2 finds other machines through DDS. `robot_link.bash` sets this up for Wi-Fi: it chooses CycloneDDS and tells each machine the IP of the other. **Run it in every terminal**, after sourcing ROS, with the IP of the *other* machine:

```bash
# PC terminal                                   # Pi terminal
source install/agv_pc/share/agv_pc/scripts/robot_link.bash <pi-ip>
                                                source src/agv_pc/scripts/robot_link.bash <pc-ip>
```

Both machines must print the same `domain=` number (default 10). To change it, `export ROS_DOMAIN_ID=<n>` before sourcing on both. To use a specific network card, `export LINK_IFACE=wlan0` first (the Pi) or the name from `ip a` (the PC, for example `wlp7s0`).

To avoid typing it each time, add the lines to `~/.bashrc` on each machine:

```bash
source /opt/ros/jazzy/setup.bash
source <workspace>/install/setup.bash
source <workspace>/src/agv_pc/scripts/robot_link.bash <other-ip>
```

### H. Test the link before using the robot

On the Pi: `ros2 run demo_nodes_cpp talker` (needs `sudo apt install ros-jazzy-demo-nodes-cpp`).
On the PC: `ros2 run demo_nodes_cpp listener` (comes with the desktop install).

The PC should print `I heard: [Hello World: ...]`. If it does, the Wi-Fi link works. If not, see the table at the end of this section.

### I. Time sync

TF messages from the Pi carry the Pi's clock. If the clocks differ by more than a fraction of a second, Nav2 and RViz drop them. `chrony` is installed by the script and syncs from the internet. Check on both machines:

```bash
chronyc tracking     # "System time" offset should be well under 0.1 s
```

### J. Typical session

1. **Pi:** power on, wait for Wi-Fi. Start the robot (from the PC, one line):
   ```bash
   ESP32_PORT=/dev/serial/by-path/<esp32> LIDAR_PORT=/dev/serial/by-path/<lidar> \
     install/agv_pc/share/agv_pc/scripts/robot_ctl.sh <user>@<pi-ip> start
   ```
   Or log in to the Pi and run `ros2 launch agv_control robot.launch.py esp32_port:=... lidar:=true lidar_port:=...`.
2. **PC:** `ros2 launch agv_pc pc_link.launch.py` (relay and link monitor).
3. **PC:** `ros2 launch agv_nav2 mapping.launch.py`, or `navigation.launch.py map:=...`.

### Link problems

| Symptom | Fix |
|---|---|
| `ping` to the Pi fails | Not the same network, guest Wi-Fi, wrong IP, or a firewall. Use `hostname -I` on the Pi |
| `ssh` asks for a password every time | Run `ssh-copy-id` (step C) |
| Talker/listener test shows nothing | `robot_link.bash` not sourced in that terminal, wrong peer IP, different `ROS_DOMAIN_ID`, or `ufw` blocking UDP |
| Works for a while, then stops | The Pi's IP changed (reserve it in the router), or weak Wi-Fi |
| `librmw_cyclonedds_cpp.so` not found | `sudo apt install ros-jazzy-rmw-cyclonedds-cpp` |
| `ros2 topic list` shows topics but no data | Wi-Fi power saving or weak signal: `sudo iw dev wlan0 set power_save off` on the Pi |

## Navigation with Nav2 (runs on the PC)

```
PC:  Nav2 / SLAM Toolbox / RViz --/cmd_vel--> agv_pc relay --/diff_drive_controller/cmd_vel--+
                                                                                             | Wi-Fi (DDS)
Pi:  ESP32 <- ros2_control (diff_drive_controller) <-----------------------------------------+
     lidar -> /scan, odometry, TF  ------------------------------------------------------------> PC
```

The Pi only runs `agv_control` (motors, odometry, TF) and the lidar. All the heavy work is on the PC.

### 1. Install

On the **PC** (needs internet, installs Nav2, SLAM Toolbox, CycloneDDS, chrony):

```bash
bash setup_lidar.sh pc
```

On the **Pi** (no Nav2): `bash setup_lidar.sh` as before. It now also installs CycloneDDS, chrony and tmux. Copy `src/` again so the Pi gets `src/agv_pc/scripts/robot_link.bash`.

### 2. Connect the PC and the Pi

Both must be on the same network. Find the Pi address (`hostname -I` on the Pi). In **every terminal** on each machine, after sourcing ROS and the workspace, run (with the IP of the *other* machine):

```bash
source install/agv_pc/share/agv_pc/scripts/robot_link.bash <pi-ip>   # on the PC
source src/agv_pc/scripts/robot_link.bash <pc-ip>                      # on the Pi
```

This sets `ROS_DOMAIN_ID=10`, CycloneDDS and unicast discovery. Set `LINK_IFACE=wlan0` first if the wrong network interface is picked.

Keep the clocks in sync, or TF from the Pi looks "from the future" or "too old" on the PC. `chrony` is installed and usually enough; check with `chronyc tracking` on both.

### 3. Start the robot (Pi)

On the Pi:

```bash
ros2 launch agv_control robot.launch.py esp32_port:=<ESP32 port> lidar:=true lidar_port:=<lidar port>
```

or from the PC, over SSH (runs in a tmux session on the Pi):

```bash
ESP32_PORT=/dev/serial/by-path/<esp32> LIDAR_PORT=/dev/serial/by-path/<lidar> \
  install/agv_pc/share/agv_pc/scripts/robot_ctl.sh <user>@<pi-ip> start    # also: stop | status | logs | shell
```

### 4. Check the link (PC)

```bash
ros2 launch agv_pc pc_link.launch.py rviz:=true
```

This starts the Twist to TwistStamped relay (Nav2 publishes `/cmd_vel`, the robot wants `/diff_drive_controller/cmd_vel`) and prints, every 2 s, how fast `/scan`, odometry and joint states arrive. `NO DATA` means that topic is not coming through; check step 2 and step 3.

Drive by hand to confirm (the relay is not needed for this):

```bash
ros2 run teleop_twist_keyboard teleop_twist_keyboard --ros-args -p stamped:=true -p frame_id:=base_footprint \
  -p speed:=0.15 -p turn:=0.8 -r cmd_vel:=/diff_drive_controller/cmd_vel
```

### 5. Make a map (PC)

Keep `pc_link.launch.py` running, then in another terminal:

```bash
ros2 launch agv_nav2 mapping.launch.py
```

Drive around slowly (keyboard as above, or click "Nav2 Goal" in RViz). When the map looks right:

```bash
ros2 run nav2_map_server map_saver_cli -f ~/Documents/projects/small_agv/src/agv_nav2/maps/map
```

### 6. Navigate on the map (PC)

Stop the mapping launch, then:

```bash
ros2 launch agv_nav2 navigation.launch.py map:=$HOME/Documents/projects/small_agv/src/agv_nav2/maps/map.yaml
```

In RViz: **2D Pose Estimate** where the robot really is, then **Nav2 Goal**.

Nav2 settings are in `src/agv_nav2/config/nav2_params.yaml` (speeds match the limits in `agv_control/config/controllers.yaml`; footprint is a 0.14 m radius circle). The relay also clamps commands to 0.25 m/s and 1.5 rad/s.

| Symptom | Check |
|---|---|
| Nothing appears on the PC (`ros2 topic list` shows no `/scan`) | `robot_link.bash` run on both machines in that terminal, same `ROS_DOMAIN_ID`, firewall allows UDP, correct peer IPs |
| `Message Filter dropping message` / TF extrapolation errors | Clocks differ (`chronyc tracking`), or Wi-Fi is too slow |
| Nav2 plans but the robot does not move | `pc_link.launch.py` is not running, or `ros2 topic echo /diff_drive_controller/cmd_vel` shows nothing |
| Robot drives away from the pose shown | Odometry not calibrated (see Calibrate), or `lidar_yaw` wrong |
