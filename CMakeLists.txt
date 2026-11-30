# mros-z: Zephyr モジュールとしてのビルド定義
if(CONFIG_MROS_Z)
  zephyr_library()
  zephyr_library_sources(
    src/mros_z.c
    src/rmw_zenoh_compat.c
  )
  zephyr_include_directories(include)
endif()
