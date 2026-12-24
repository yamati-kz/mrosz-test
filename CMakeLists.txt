# mros-z: Zephyr モジュールとしてのビルド定義
if(CONFIG_MROS_Z)
  zephyr_library()
  # 機能ごとにファイルを分けている（src/mros_z_internal.h）。使わない機能は、ビルドもしない
  zephyr_library_sources(
    src/mros_z_core.c
    src/mros_z_string.c
    src/rmw_zenoh_compat.c
    src/mros_z_zenoh_hooks.c
    platform/mros_z-platform.cpp
  )

  # zenoh-pico は変更せずに使う。1.10.2 の問題は、次の関数の呼び出しを src/mros_z_zenoh_hooks.c へ回して避ける
  zephyr_ld_options(
    -Wl,--wrap=_z_tcp_write
    -Wl,--wrap=_z_tcp_read
    -Wl,--wrap=_z_link_recv_t_msg
    -Wl,--wrap=_zp_unicast_read_task_fn
    -Wl,--wrap=_z_unicast_handle_transport_message
  )
  if(CONFIG_MROS_Z_MODE_PEER)
    zephyr_ld_options(
      -Wl,--wrap=_z_handle_network_message
      -Wl,--wrap=_z_interest_peer_disconnected
    )
  endif()
  zephyr_library_sources_ifdef(CONFIG_MROS_Z_PUBLISHER src/mros_z_publisher.c)
  zephyr_library_sources_ifdef(CONFIG_MROS_Z_SUBSCRIPTION src/mros_z_subscription.c)
  zephyr_library_sources_ifdef(CONFIG_MROS_Z_SERVICE src/mros_z_service.c)
  zephyr_library_sources_ifdef(CONFIG_MROS_Z_CLIENT src/mros_z_client.c)
  zephyr_include_directories(include platform)

  zephyr_library_sources_ifdef(CONFIG_MROS_Z_WIFI platform/wifi/wifi.c)
  zephyr_library_sources_ifdef(CONFIG_MROS_Z_CLOCK_CALIBRATION platform/stm32/clock_calib.c)
  zephyr_library_sources_ifdef(CONFIG_MROS_Z_SCOUTING_ANSWER src/mros_z_scout.c)

  if(CONFIG_MROS_Z_THREADS)
    zephyr_library_sources(src/mros_z_thread.c)
    # ツールチェーンの <thread> より先に見つかるようにする (#30)
    zephyr_include_directories(include/mros_z/compat)
  endif()

  # ARM の std::map / initializer_list で出る「GCC 7.1 で引数渡しが変わった」という ABI の注意を消す
  # （全体を同じコンパイラでビルドするので無害）。アプリ側の C++ にも効かせるため zephyr_compile_options を使う
  zephyr_compile_options($<$<COMPILE_LANGUAGE:CXX>:-Wno-psabi>)

  # zenoh-pico の lease（#42）: zenoh-pico 1.9 以降は、config.h を Kconfig から生成する。
  # mros-z の Kconfig で CONFIG_ZENOH_PICO_TRANSPORT_LEASE の既定を CONFIG_MROS_Z_ZENOH_LEASE_MS にしている。
  # どちらかだけを変えた場合に気付けるよう、値が違えばビルドを止める。
  if(NOT CONFIG_ZENOH_PICO_TRANSPORT_LEASE EQUAL CONFIG_MROS_Z_ZENOH_LEASE_MS)
    message(FATAL_ERROR "mros-z: CONFIG_ZENOH_PICO_TRANSPORT_LEASE (${CONFIG_ZENOH_PICO_TRANSPORT_LEASE}) "
      "differs from CONFIG_MROS_Z_ZENOH_LEASE_MS (${CONFIG_MROS_Z_ZENOH_LEASE_MS}). "
      "Set only CONFIG_MROS_Z_ZENOH_LEASE_MS.")
  endif()
endif()
