"""The Nav2 servers (planner, controller, behaviors, BT navigator, ...).
Included by navigation.launch.py and mapping.launch.py; no need to start it yourself.

Output topic: /cmd_vel (Twist). Run `ros2 launch agv_pc pc_link.launch.py` so it
reaches the robot as TwistStamped.
"""
from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument
from launch.substitutions import LaunchConfiguration, PathJoinSubstitution
from launch_ros.actions import Node
from launch_ros.substitutions import FindPackageShare


def generate_launch_description():
    params = LaunchConfiguration('params_file')
    remaps = [('/tf', 'tf'), ('/tf_static', 'tf_static')]

    def server(package, executable, name, extra_remaps=()):
        return Node(
            package=package, executable=executable, name=name,
            output='screen', respawn=False,
            parameters=[params],
            remappings=remaps + list(extra_remaps))

    servers = [
        'controller_server', 'smoother_server', 'planner_server',
        'behavior_server', 'bt_navigator', 'waypoint_follower',
        'velocity_smoother',
    ]

    return LaunchDescription([
        DeclareLaunchArgument(
            'params_file',
            default_value=PathJoinSubstitution(
                [FindPackageShare('agv_nav2'), 'config', 'nav2_params.yaml'])),

        # controller / behaviors -> /cmd_vel_nav -> velocity_smoother -> /cmd_vel
        server('nav2_controller', 'controller_server', 'controller_server',
               [('cmd_vel', 'cmd_vel_nav')]),
        server('nav2_smoother', 'smoother_server', 'smoother_server'),
        server('nav2_planner', 'planner_server', 'planner_server'),
        server('nav2_behaviors', 'behavior_server', 'behavior_server',
               [('cmd_vel', 'cmd_vel_nav')]),
        server('nav2_bt_navigator', 'bt_navigator', 'bt_navigator'),
        server('nav2_waypoint_follower', 'waypoint_follower', 'waypoint_follower'),
        server('nav2_velocity_smoother', 'velocity_smoother', 'velocity_smoother',
               [('cmd_vel', 'cmd_vel_nav'), ('cmd_vel_smoothed', 'cmd_vel')]),

        Node(
            package='nav2_lifecycle_manager', executable='lifecycle_manager',
            name='lifecycle_manager_navigation', output='screen',
            parameters=[{
                'use_sim_time': False,
                'autostart': True,
                'node_names': servers,
                'bond_timeout': 10.0,       # Wi-Fi friendly (default 4 s)
            }]),
    ])
