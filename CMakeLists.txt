# mros-z: Zephyr モジュールとしてのビルド定義
if(CONFIG_MROS_Z)
  zephyr_library()
  zephyr_library_sources(src/mros_z.c)
  zephyr_include_directories(include)
endif()
