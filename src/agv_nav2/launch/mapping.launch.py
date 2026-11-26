"""Build a map with SLAM Toolbox. Nav2 runs too, so you can click goals in RViz
(and let the robot explore) while the map grows.

  ros2 launch agv_nav2 mapping.launch.py            # mapping + Nav2
  ros2 launch agv_nav2 mapping.launch.py nav:=false # mapping only (drive by keyboard)

Save the map when done (name without extension):
  ros2 run nav2_map_server map_saver_cli -f ~/small_agv/src/agv_nav2/maps/map
"""
from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument, IncludeLaunchDescription
from launch.conditions import IfCondition
from launch.launch_description_sources import PythonLaunchDescriptionSource
from launch.substitutions import LaunchConfiguration, PathJoinSubstitution
from launch_ros.actions import Node
from launch_ros.substitutions import FindPackageShare


def generate_launch_description():
    pkg = FindPackageShare('agv_nav2')

    return LaunchDescription([
        DeclareLaunchArgument(
            'slam_params_file',
            default_value=PathJoinSubstitution([pkg, 'config', 'slam_toolbox.yaml'])),
        DeclareLaunchArgument(
            'params_file',
            default_value=PathJoinSubstitution([pkg, 'config', 'nav2_params.yaml'])),
        DeclareLaunchArgument('nav', default_value='true', description='Also start Nav2'),
        DeclareLaunchArgument('rviz', default_value='true', description='Start RViz'),

        IncludeLaunchDescription(
            PythonLaunchDescriptionSource(
                PathJoinSubstitution(
                    [FindPackageShare('slam_toolbox'), 'launch', 'online_async_launch.py'])),
            launch_arguments={
                'slam_params_file': LaunchConfiguration('slam_params_file'),
                'use_sim_time': 'false',
            }.items()),

        IncludeLaunchDescription(
            PythonLaunchDescriptionSource(
                PathJoinSubstitution([pkg, 'launch', 'nav_stack.launch.py'])),
            launch_arguments={'params_file': LaunchConfiguration('params_file')}.items(),
            condition=IfCondition(LaunchConfiguration('nav'))),

        Node(
            package='rviz2', executable='rviz2', name='rviz2',
            arguments=['-d', PathJoinSubstitution(
                [FindPackageShare('nav2_bringup'), 'rviz', 'nav2_default_view.rviz'])],
            condition=IfCondition(LaunchConfiguration('rviz')),
            output='screen'),
    ])
