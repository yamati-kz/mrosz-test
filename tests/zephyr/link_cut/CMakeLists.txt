# 通信の切断からの復帰を確かめる試験用のアプリ（tools/link_cut_test.py が使う）
cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(link_cut)

target_sources(app PRIVATE src/main.cpp)

if(CONFIG_LINK_CUT_W5500_MONITOR)
  # W5500 のレジスタと TCP の状態を読むため、Zephyr の内部のヘッダを使う
  target_sources(app PRIVATE src/w5500_monitor.c)
  target_include_directories(app PRIVATE ${ZEPHYR_BASE}/drivers/ethernet ${ZEPHYR_BASE}/drivers/ethernet/wiznet
                                         ${ZEPHYR_BASE}/subsys/net/ip)
endif()
