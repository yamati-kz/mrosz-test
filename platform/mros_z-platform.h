/* mros-z の、環境に依存する処理（ネットワーク接続） */
#ifndef MROS_Z_PLATFORM_H_
#define MROS_Z_PLATFORM_H_

#define MROS_Z_PLATFORM_NAME "mros-z"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief ネットワークにつなぎ、IPv4 アドレスが付くまで待つ
 *
 * CONFIG_MROS_Z_WIFI=y なら、先に Wi-Fi の AP へ接続する。アドレスは DHCPv4 で受け取る。
 * CONFIG_MROS_Z_IPV4_ADDR を設定したときは、DHCPv4 を使わず、そのアドレスを付ける。
 * すでにアドレスがあれば、すぐ戻る。待つ時間は CONFIG_MROS_Z_NETWORK_TIMEOUT_SEC。
 *
 * @return 0 なら成功、-ENODEV はネットワーク I/F なし、-ETIMEDOUT は時間切れ、
 *         -EINVAL は固定のアドレスの書き間違い、それ以外の負の値は Wi-Fi の接続要求の失敗
 */
int mros_z_platform_network_connect(void);

#ifdef __cplusplus
}
#endif

#endif /* MROS_Z_PLATFORM_H_ */
