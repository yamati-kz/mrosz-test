#include <errno.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/net/dhcpv4.h>
#include <zephyr/net/net_if.h>
#include <zephyr/net/net_mgmt.h>

#include "net_helper.h"

LOG_MODULE_REGISTER(net_helper, LOG_LEVEL_INF);

static struct net_mgmt_event_callback mgmt_cb;
static K_SEM_DEFINE(got_ip, 0, 1);

static void ipv4_handler(struct net_mgmt_event_callback *cb, uint64_t mgmt_event,
			 struct net_if *iface)
{
	ARG_UNUSED(cb);
	ARG_UNUSED(iface);

	if (mgmt_event == NET_EVENT_IPV4_ADDR_ADD) {
		k_sem_give(&got_ip);
	}
}

int net_helper_wait_ipv4(k_timeout_t timeout)
{
	struct net_if *iface = net_if_get_default();

	if (iface == NULL) {
		LOG_ERR("no network interface");
		return -ENODEV;
	}

	net_mgmt_init_event_callback(&mgmt_cb, ipv4_handler, NET_EVENT_IPV4_ADDR_ADD);
	net_mgmt_add_event_callback(&mgmt_cb);

	LOG_INF("starting DHCPv4...");
	net_dhcpv4_start(iface);

	if (k_sem_take(&got_ip, timeout) != 0) {
		LOG_ERR("DHCPv4 timeout");
		return -ETIMEDOUT;
	}

	LOG_INF("IPv4 address assigned");
	return 0;
}
