from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument
from launch.conditions import IfCondition
from launch.substitutions import Command, LaunchConfiguration, PathJoinSubstitution
from launch_ros.actions import Node
from launch_ros.parameter_descriptions import ParameterValue
from launch_ros.substitutions import FindPackageShare


def generate_launch_description():
    pkg = FindPackageShare('agv_control')

    robot_description = ParameterValue(
        Command([
            'xacro ', PathJoinSubstitution([pkg, 'urdf', 'agv.urdf.xacro']),
            ' caster_mode:=ball use_gazebo:=false',
            ' serial_port:=', LaunchConfiguration('esp32_port'),
        ]),
        value_type=str,
    )

    return LaunchDescription([
        DeclareLaunchArgument(
            'esp32_port', default_value='/dev/ttyUSB0',
            description='ESP32 serial port'),
        DeclareLaunchArgument(
            'lidar', default_value='false', description='Also start the lidar'),
        DeclareLaunchArgument(
            'lidar_port', default_value='/dev/ttyUSB1',
            description='Lidar serial port'),

        Node(
            package='robot_state_publisher',
            executable='robot_state_publisher',
            parameters=[{'robot_description': robot_description}],
        ),
        Node(
            package='controller_manager',
            executable='ros2_control_node',
            parameters=[PathJoinSubstitution([pkg, 'config', 'controllers.yaml'])],
            output='screen',
        ),
        Node(
            package='controller_manager',
            executable='spawner',
            arguments=['joint_state_broadcaster', 'diff_drive_controller'],
            output='screen',
        ),
        Node(
            package='ydlidar_ros2_driver',
            executable='ydlidar_ros2_driver_node',
            name='ydlidar_ros2_driver_node',
            parameters=[
                PathJoinSubstitution(
                    [FindPackageShare('agv_lidar'), 'config', 'ydlidar_x2.yaml']),
                {'port': LaunchConfiguration('lidar_port')},
            ],
            condition=IfCondition(LaunchConfiguration('lidar')),
            output='screen',
        ),
    ])
