# mros-z: Zephyr モジュールとしてのビルド定義
if(CONFIG_MROS_Z)
  zephyr_library()
  zephyr_library_sources(
    src/mros_z.c
    src/rmw_zenoh_compat.c
    platform/mros_z-platform.cpp
  )
  zephyr_include_directories(include platform)

  if(CONFIG_MROS_Z_THREADS)
    zephyr_library_sources(src/mros_z_thread.c)
    # ツールチェーンの <thread> より先に見つかるようにする (#30)
    zephyr_include_directories(include/mros_z/compat)
  endif()

  # ARM の std::map / initializer_list で出る「GCC 7.1 で引数渡しが変わった」という ABI の注意を消す
  # （全体を同じコンパイラでビルドするので無害）。アプリ側の C++ にも効かせるため zephyr_compile_options を使う
  zephyr_compile_options($<$<COMPILE_LANGUAGE:CXX>:-Wno-psabi>)
endif()
