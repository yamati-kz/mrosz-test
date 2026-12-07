cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(parameter_cpp)

target_sources(app PRIVATE
  src/main.cpp
  ../common/src/net_helper.c
)
target_include_directories(app PRIVATE ../common/include)

# デバッグ用: west build ... -DABORT_TRACE=ON で、致命的エラーのとき、スタックのアドレスを表示する
if(ABORT_TRACE)
  target_sources(app PRIVATE src/abort_trace.c)
endif()
