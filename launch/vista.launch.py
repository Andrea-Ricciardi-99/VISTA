import os
from ament_index_python.packages import get_package_share_directory
from launch import LaunchDescription
from launch_ros.actions import ComposableNodeContainer
from launch_ros.descriptions import ComposableNode

def generate_launch_description():
    """
    Launch file for the VISTA project, starting the GemmaPerceptionNode component.
    """
    pkg_share = get_package_share_directory('vista')
    
    # Path to the parameters file
    params_file = os.path.join(pkg_share, 'config', 'vista_params.yaml')

    # Define the composable node for the perception system
    gemma_perception_component = ComposableNode(
        package='vista',
        plugin='vista::GemmaPerceptionNode',
        name='gemma_perception_node',
        parameters=[params_file],
        extra_arguments=[{'use_intra_process_comms': True}]
    )

    # Define the composable node for the behavior tree system
    behavior_tree_component = ComposableNode(
        package='vista',
        plugin='vista::BehaviorTreeNode',
        name='behavior_tree_node',
        parameters=[params_file],
        extra_arguments=[{'use_intra_process_comms': True}]
    )

    # Define the container to host the components
    container = ComposableNodeContainer(
        name='vista_container',
        namespace='',
        package='rclcpp_components',
        executable='component_container_mt', # Use multi-threaded container
        composable_node_descriptions=[
            gemma_perception_component,
            behavior_tree_component
        ],
        output='screen',
        emulate_tty=True,
    )

    return LaunchDescription([container])
