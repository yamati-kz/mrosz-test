cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(action_client_fibonacci_cpp)

target_sources(app PRIVATE
  src/main.cpp
  ../common/src/net_helper.c
)
target_include_directories(app PRIVATE ../common/include)
