/* mros-z の、Wi-Fi（ステーション）への接続。CONFIG_MROS_Z_WIFI=y のときだけ使う */
#ifndef MROS_Z_PLATFORM_WIFI_H_
#define MROS_Z_PLATFORM_WIFI_H_

#include <zephyr/net/net_if.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Wi-Fi の AP に接続し、結果が出るまで待つ
 *
 * SSID とパスワードは、Zephyr 標準の CONFIG_WIFI_CREDENTIALS_STATIC_SSID /
 * CONFIG_WIFI_CREDENTIALS_STATIC_PASSWORD を使う。パスワードはログに出さない。
 * 待つ時間は CONFIG_MROS_Z_NETWORK_TIMEOUT_SEC。
 *
 * @return 0 なら成功、-ETIMEDOUT は時間切れ、それ以外の負の値は接続要求の失敗
 */
int mros_z_wifi_connect(struct net_if *iface);

#ifdef __cplusplus
}
#endif

#endif /* MROS_Z_PLATFORM_WIFI_H_ */
