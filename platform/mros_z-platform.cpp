/* mros-z の、環境に依存する処理（ネットワーク接続）。C++ の標準ライブラリは使わない */
#include <errno.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
/* net_if.h は dhcpv4.h より先に include する（逆だと struct net_if の型が合わない） */
#include <zephyr/net/net_if.h>
#include <zephyr/net/dhcpv4.h>
#include <zephyr/net/net_ip.h>
#include <zephyr/net/net_mgmt.h>

#include "mros_z-platform.h"
#if defined(CONFIG_MROS_Z_WIFI)
#include "wifi/wifi.h"
#endif

LOG_MODULE_REGISTER(mros_z_platform, CONFIG_MROS_Z_LOG_LEVEL);

#if defined(CONFIG_MROS_Z_STATIC_IPV4)
/* CONFIG_MROS_Z_IPV4_ADDR のアドレスを付ける。DHCP は使わない */
static int set_static_ipv4(struct net_if *iface)
{
	struct net_in_addr addr, netmask, gateway;

	if (net_addr_pton(NET_AF_INET, CONFIG_MROS_Z_IPV4_ADDR, &addr) != 0 ||
	    net_addr_pton(NET_AF_INET, CONFIG_MROS_Z_IPV4_NETMASK, &netmask) != 0) {
		LOG_ERR("invalid static IPv4 address: %s / %s", CONFIG_MROS_Z_IPV4_ADDR,
			CONFIG_MROS_Z_IPV4_NETMASK);
		return -EINVAL;
	}
	if (sizeof(CONFIG_MROS_Z_IPV4_GATEWAY) > 1 &&
	    net_addr_pton(NET_AF_INET, CONFIG_MROS_Z_IPV4_GATEWAY, &gateway) != 0) {
		LOG_ERR("invalid IPv4 gateway: %s", CONFIG_MROS_Z_IPV4_GATEWAY);
		return -EINVAL;
	}

	/* リンクが上がる前にアドレスを付けると、すぐ後の Zenoh の接続が失敗する */
	k_timepoint_t end = sys_timepoint_calc(K_SECONDS(CONFIG_MROS_Z_NETWORK_TIMEOUT_SEC));

	while (!net_if_is_up(iface)) {
		if (sys_timepoint_expired(end)) {
			LOG_ERR("network link timeout");
			return -ETIMEDOUT;
		}
		k_sleep(K_MSEC(50));
	}

	if (net_if_ipv4_addr_lookup(&addr, nullptr) != nullptr) {
		return 0; /* 2 回目の呼び出し */
	}
	if (net_if_ipv4_addr_add(iface, &addr, NET_ADDR_MANUAL, 0) == nullptr) {
		LOG_ERR("cannot set the static IPv4 address");
		return -ENOMEM;
	}
	net_if_ipv4_set_netmask_by_addr(iface, &addr, &netmask);
	if (sizeof(CONFIG_MROS_Z_IPV4_GATEWAY) > 1) {
		net_if_ipv4_set_gw(iface, &gateway);
	}
	LOG_INF("static IPv4 address: %s", CONFIG_MROS_Z_IPV4_ADDR);
	return 0;
}
#else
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

/* IPv4 アドレスが付くまで待つ（DHCP が有効なら開始する） */
static int wait_ipv4(struct net_if *iface)
{
	int ret = 0;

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
#endif /* CONFIG_MROS_Z_STATIC_IPV4 */

extern "C" int mros_z_platform_network_connect(void)
{
	struct net_if *iface = net_if_get_default();

	if (iface == nullptr) {
		LOG_ERR("no network interface");
		return -ENODEV;
	}

#if defined(CONFIG_MROS_Z_WIFI)
	/*
	 * Ethernet と違い、先に AP へ接続する。つながっていれば（2 回目の呼び出し）何もしない。
	 * アドレスの有無では判断しない（Zephyr の設定などで、接続より先に付いていることがある）
	 */
	if (!net_if_is_up(iface)) {
		int ret = mros_z_wifi_connect(iface);

		if (ret != 0) {
			return ret;
		}
	}
#endif

#if defined(CONFIG_MROS_Z_STATIC_IPV4)
	return set_static_ipv4(iface);
#else
	return wait_ipv4(iface);
#endif
}
