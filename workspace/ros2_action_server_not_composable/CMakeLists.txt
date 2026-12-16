cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(ros2_action_server_not_composable)

# ROS 2 公式の minimal_action_server（関数版）を、修正せずにそのままビルドする。
# 事前に: git clone -b jazzy https://github.com/ros2/examples ~/ros2_examples
set(ROS2_EXAMPLES_DIR "$ENV{HOME}/ros2_examples" CACHE PATH "ros2/examples (jazzy) のクローン先")
set(ROS2_SRC "${ROS2_EXAMPLES_DIR}/rclcpp/actions/minimal_action_server/not_composable.cpp")
if(NOT EXISTS "${ROS2_SRC}")
  message(FATAL_ERROR "${ROS2_SRC} が見つかりません。\n"
    "git clone -b jazzy https://github.com/ros2/examples ~/ros2_examples を実行するか、"
    "-DROS2_EXAMPLES_DIR=<クローン先> を指定してください。")
endif()

target_sources(app PRIVATE ${ROS2_SRC})
