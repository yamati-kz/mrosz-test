/* mros-z の、環境に依存する処理（ネットワーク接続）。C++ の標準ライブラリは使わない */
#include <errno.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
/* net_if.h は dhcpv4.h より先に include する（逆だと struct net_if の型が合わない） */
#include <zephyr/net/net_if.h>
#include <zephyr/net/dhcpv4.h>
#include <zephyr/net/net_mgmt.h>

#include "mros_z-platform.h"
#if defined(CONFIG_MROS_Z_WIFI)
#include "wifi/wifi.h"
#endif

LOG_MODULE_REGISTER(mros_z_platform, CONFIG_MROS_Z_LOG_LEVEL);

static K_SEM_DEFINE(net_ready, 0, 1);
static struct net_mgmt_event_callback net_cb;

static void net_ipv4_handler(struct net_mgmt_event_callback *cb, uint64_t mgmt_event,
			     struct net_if *iface)
{
	ARG_UNUSED(cb);
	ARG_UNUSED(iface);

	if (mgmt_event == NET_EVENT_IPV4_ADDR_ADD) {
		k_sem_give(&net_ready);
	}
}

extern "C" int mros_z_platform_network_connect(void)
{
	struct net_if *iface = net_if_get_default();
	int ret = 0;

	if (iface == nullptr) {
		LOG_ERR("no network interface");
		return -ENODEV;
	}

#if defined(CONFIG_MROS_Z_WIFI)
	/* Ethernet と違い、先に AP へ接続する。すでにアドレスがあれば（2 回目の呼び出し）何もしない */
	if (net_if_ipv4_get_global_addr(iface, NET_ADDR_PREFERRED) == nullptr) {
		ret = mros_z_wifi_connect(iface);
		if (ret != 0) {
			return ret;
		}
	}
#endif

	/* 先にコールバックを登録してから確認する（確認と登録の間に付いても取りこぼさない） */
	net_mgmt_init_event_callback(&net_cb, net_ipv4_handler, NET_EVENT_IPV4_ADDR_ADD);
	net_mgmt_add_event_callback(&net_cb);

	if (net_if_ipv4_get_global_addr(iface, NET_ADDR_PREFERRED) == nullptr) {
		LOG_INF("waiting for an IPv4 address...");
#if defined(CONFIG_NET_DHCPV4)
		net_dhcpv4_start(iface);
#endif
		if (k_sem_take(&net_ready, K_SECONDS(CONFIG_MROS_Z_NETWORK_TIMEOUT_SEC)) != 0) {
			LOG_ERR("IPv4 address timeout");
			ret = -ETIMEDOUT;
		}
	}

	net_mgmt_del_event_callback(&net_cb);
	return ret;
}
