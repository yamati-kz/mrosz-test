/* mros-z の、Wi-Fi（ステーション）への接続 */
#include <errno.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/net/net_mgmt.h>
#include <zephyr/net/wifi_mgmt.h>

#include "wifi.h"

LOG_MODULE_REGISTER(mros_z_wifi, CONFIG_MROS_Z_LOG_LEVEL);

static K_SEM_DEFINE(wifi_connected, 0, 1);
static struct net_mgmt_event_callback wifi_cb;

static void wifi_handler(struct net_mgmt_event_callback *cb, uint64_t mgmt_event,
			 struct net_if *iface)
{
	const struct wifi_status *status = cb->info;

	ARG_UNUSED(iface);

	if (mgmt_event == NET_EVENT_WIFI_CONNECT_RESULT && status != NULL && status->status == 0) {
		k_sem_give(&wifi_connected);
		return;
	}
	/* ESP32 のドライバは、接続できなかったことを切断のイベントで知らせ、自動でやり直す */
	LOG_WRN("Wi-Fi connection failed or lost");
}

int mros_z_wifi_connect(struct net_if *iface)
{
	int ret;

	k_sem_reset(&wifi_connected);
	net_mgmt_init_event_callback(&wifi_cb, wifi_handler,
				     NET_EVENT_WIFI_CONNECT_RESULT |
					     NET_EVENT_WIFI_DISCONNECT_RESULT);
	net_mgmt_add_event_callback(&wifi_cb);

	LOG_INF("connecting to Wi-Fi '%s'...", CONFIG_WIFI_CREDENTIALS_STATIC_SSID);
	ret = net_mgmt(NET_REQUEST_WIFI_CONNECT_STORED, iface, NULL, 0);
	if (ret != 0) {
		LOG_ERR("Wi-Fi connect request failed (%d)", ret);
	} else if (k_sem_take(&wifi_connected, K_SECONDS(CONFIG_MROS_Z_NETWORK_TIMEOUT_SEC)) != 0) {
		LOG_ERR("Wi-Fi timeout (check the SSID, the password, 2.4 GHz, WPA2 and DHCP)");
		ret = -ETIMEDOUT;
	} else {
		LOG_INF("Wi-Fi connected");
	}

	net_mgmt_del_event_callback(&wifi_cb);
	return ret;
}
