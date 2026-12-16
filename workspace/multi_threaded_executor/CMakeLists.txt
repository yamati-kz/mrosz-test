cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(multi_threaded_executor)

target_sources(app PRIVATE src/main.cpp)

# 比較用: west build ... -DSINGLE_THREADED=ON で、同じコールバックを SingleThreadedExecutor で動かす
if(SINGLE_THREADED)
  target_compile_definitions(app PRIVATE USE_SINGLE_THREADED)
endif()
