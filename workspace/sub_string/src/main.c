/* sub_string: /chatter の std_msgs/msg/String を受信してログに出す */
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include <mros_z/mros_z.h>

#include "net_helper.h"

LOG_MODULE_REGISTER(sub_string, LOG_LEVEL_INF);

static void on_chatter(const char *data, void *user_data)
{
	ARG_UNUSED(user_data);
	LOG_INF("received: %s", data);
}

int main(void)
{
	int ret;

	ret = net_helper_wait_ipv4(K_SECONDS(60));
	if (ret != 0) {
		return ret;
	}

	ret = mros_z_init(NULL); /* NULL: CONFIG_MROS_Z_LOCATOR を使う */
	if (ret != 0) {
		LOG_ERR("mros_z_init failed: %d", ret);
		return ret;
	}

	mros_z_subscription_t *sub =
		mros_z_create_subscription_string("chatter", on_chatter, NULL);

	if (sub == NULL) {
		LOG_ERR("create_subscription failed");
		return -1;
	}

	k_sleep(K_FOREVER);
	return 0;
}
