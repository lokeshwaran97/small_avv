"""Navigate on a saved map (map_server + AMCL + Nav2).

  ros2 launch agv_nav2 navigation.launch.py map:=/path/to/map.yaml

Then in RViz: "2D Pose Estimate" to place the robot, "Nav2 Goal" to send it somewhere.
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
    params = LaunchConfiguration('params_file')
    remaps = [('/tf', 'tf'), ('/tf_static', 'tf_static')]

    return LaunchDescription([
        DeclareLaunchArgument(
            'map', default_value=PathJoinSubstitution([pkg, 'maps', 'map.yaml']),
            description='Full path to the map yaml (made by save_map)'),
        DeclareLaunchArgument(
            'params_file',
            default_value=PathJoinSubstitution([pkg, 'config', 'nav2_params.yaml'])),
        DeclareLaunchArgument('rviz', default_value='true', description='Start RViz'),

        Node(
            package='nav2_map_server', executable='map_server', name='map_server',
            output='screen', parameters=[params, {'yaml_filename': LaunchConfiguration('map')}],
            remappings=remaps),
        Node(
            package='nav2_amcl', executable='amcl', name='amcl',
            output='screen', parameters=[params], remappings=remaps),
        Node(
            package='nav2_lifecycle_manager', executable='lifecycle_manager',
            name='lifecycle_manager_localization', output='screen',
            parameters=[{
                'use_sim_time': False,
                'autostart': True,
                'node_names': ['map_server', 'amcl'],
                'bond_timeout': 10.0,
            }]),

        IncludeLaunchDescription(
            PythonLaunchDescriptionSource(
                PathJoinSubstitution([pkg, 'launch', 'nav_stack.launch.py'])),
            launch_arguments={'params_file': params}.items()),

        Node(
            package='rviz2', executable='rviz2', name='rviz2',
            arguments=['-d', PathJoinSubstitution(
                [FindPackageShare('nav2_bringup'), 'rviz', 'nav2_default_view.rviz'])],
            condition=IfCondition(LaunchConfiguration('rviz')),
            output='screen'),
    ])
