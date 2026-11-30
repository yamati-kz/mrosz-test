/* pub_string: std_msgs/msg/String を /chatter に 1 秒周期で publish する */
#include <stdio.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include <mros_z/mros_z.h>

#include "net_helper.h"

LOG_MODULE_REGISTER(pub_string, LOG_LEVEL_INF);

int main(void)
{
	char buf[64];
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

	mros_z_publisher_t *pub = mros_z_create_publisher_string("chatter");

	if (pub == NULL) {
		LOG_ERR("create_publisher failed");
		return -1;
	}

	for (int i = 0;; i++) {
		snprintf(buf, sizeof(buf), "Hello mros-z: %d", i);

		ret = mros_z_publish_string(pub, buf);
		if (ret != 0) {
			LOG_WRN("publish failed: %d", ret);
		} else {
			LOG_INF("published: %s", buf);
		}
		k_sleep(K_SECONDS(1));
	}

	return 0;
}
