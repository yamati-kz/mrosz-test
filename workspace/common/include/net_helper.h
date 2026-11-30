/* サンプル共通: DHCP で IPv4 アドレスが付くまで待つ小さなヘルパ */
#ifndef NET_HELPER_H_
#define NET_HELPER_H_

#include <zephyr/kernel.h>

/**
 * @brief DHCPv4 を開始し、IPv4 アドレスが付くまで待つ
 * @return 0 なら成功、タイムアウトなら -ETIMEDOUT
 */
int net_helper_wait_ipv4(k_timeout_t timeout);

#endif /* NET_HELPER_H_ */
