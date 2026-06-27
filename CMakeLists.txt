cmake_minimum_required(VERSION 3.8)
project(vista)

# Compiler settings
if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Find dependencies
find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(rclcpp_components REQUIRED)
find_package(ament_index_cpp REQUIRED)
find_package(sensor_msgs REQUIRED)
find_package(cv_bridge REQUIRED)
find_package(OpenCV REQUIRED)
find_package(rosidl_default_generators REQUIRED)
find_package(std_msgs REQUIRED)

# Add vendored BehaviorTree.CPP library
add_subdirectory(src/third_party/behaviortree_cpp)

# Generate custom messages
rosidl_generate_interfaces(${PROJECT_NAME}
  "msg/VLMData.msg"
  DEPENDENCIES std_msgs
)

# Create a single component library for all nodes
add_library(vista_components SHARED
  src/gemma_perception_node.cpp
  src/behavior_tree_node.cpp
)

# Add includes to the component library
target_include_directories(vista_components PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>
  ${OpenCV_INCLUDE_DIRS}
  ${cv_bridge_INCLUDE_DIRS}
)

# Apply ROS dependencies to the component library
ament_target_dependencies(vista_components
  "rclcpp"
  "rclcpp_components"
  "ament_index_cpp"
  "sensor_msgs"
  "cv_bridge"
  "std_msgs"
)

# Link against the generated messages
rosidl_get_typesupport_target(cpp_typesupport_target "${PROJECT_NAME}" "rosidl_typesupport_cpp")
target_link_libraries(vista_components "${cpp_typesupport_target}")

# Link against system and vendored libraries
target_link_libraries(vista_components
  ${OpenCV_LIBRARIES}
  behaviortree_cpp
)

# Register GemmaPerceptionNode
rclcpp_components_register_node(vista_components
  PLUGIN "vista::GemmaPerceptionNode"
  EXECUTABLE "gemma_perception_node"
)

# Register BehaviorTreeNode
rclcpp_components_register_node(vista_components
  PLUGIN "vista::BehaviorTreeNode"
  EXECUTABLE "behavior_tree_node"
)

# Install the component library
install(TARGETS
  vista_components
  ARCHIVE DESTINATION lib
  LIBRARY DESTINATION lib
  RUNTIME DESTINATION bin
)

# Install headers and launch files
install(DIRECTORY
  include/
  DESTINATION include
)

install(DIRECTORY
  launch
  config
  DESTINATION share/${PROJECT_NAME}
)

ament_export_dependencies(rosidl_default_runtime)

ament_package()
