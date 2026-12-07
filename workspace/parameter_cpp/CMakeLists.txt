cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(parameter_cpp)

target_sources(app PRIVATE
  src/main.cpp
  ../common/src/net_helper.c
)
target_include_directories(app PRIVATE ../common/include)

# デバッグ用: west build ... -DABORT_TRACE=ON で、abort() の呼び出し元を表示する
if(ABORT_TRACE)
  target_sources(app PRIVATE src/abort_trace.c)
  target_link_options(app PRIVATE -Wl,--wrap=abort)
endif()
