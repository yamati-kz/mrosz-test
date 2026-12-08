# C の API（mros_z.h）が、C のアプリからビルドできることを確認する（CI 用）
cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(c_api)

target_sources(app PRIVATE src/main.c)
