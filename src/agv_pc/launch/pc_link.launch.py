"""PC side of the robot link: converts Nav2's Twist to the robot's TwistStamped,
prints link statistics, and optionally opens RViz with the lidar view.

Start the robot bringup on the Pi first (see README), then:
  ros2 launch agv_pc pc_link.launch.py
"""
from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument
from launch.conditions import IfCondition
from launch.substitutions import LaunchConfiguration, PathJoinSubstitution
from launch_ros.actions import Node
from launch_ros.substitutions import FindPackageShare


def generate_launch_description():
    return LaunchDescription([
        DeclareLaunchArgument(
            'rviz', default_value='false',
            description='Open RViz with the lidar view (agv_lidar)'),
        DeclareLaunchArgument(
            'relay', default_value='true',
            description='Convert /cmd_vel (Twist) to /diff_drive_controller/cmd_vel (TwistStamped)'),
        DeclareLaunchArgument(
            'monitor', default_value='true',
            description='Print the rate of /scan, odometry and joint states every 2 s'),

        Node(
            package='agv_pc', executable='cmd_vel_relay.py',
            name='cmd_vel_relay', output='screen',
            condition=IfCondition(LaunchConfiguration('relay'))),
        Node(
            package='agv_pc', executable='link_monitor.py',
            name='link_monitor', output='screen',
            condition=IfCondition(LaunchConfiguration('monitor'))),
        Node(
            package='rviz2', executable='rviz2',
            arguments=['-d', PathJoinSubstitution(
                [FindPackageShare('agv_lidar'), 'rviz', 'lidar.rviz'])],
            condition=IfCondition(LaunchConfiguration('rviz'))),
    ])
