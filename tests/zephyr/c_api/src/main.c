/* c_api: C の API（mros_z.h）のビルド確認。/chatter の String を publish / subscribe する */
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include <mros_z/mros_z.h>

LOG_MODULE_REGISTER(c_api, LOG_LEVEL_INF);

static void on_chatter(const char *data, void *user_data)
{
	ARG_UNUSED(user_data);
	LOG_INF("received: %s", data);
}

int main(void)
{
	/* NULL: CONFIG_MROS_Z_LOCATOR を使う。IPv4 アドレスの取得待ちも中で行う */
	int ret = mros_z_init(NULL);

	if (ret != 0) {
		LOG_ERR("mros_z_init failed: %d", ret);
		return ret;
	}

	mros_z_publisher_t *pub = mros_z_create_publisher_string("chatter");
	mros_z_subscription_t *sub =
		mros_z_create_subscription_string("chatter", on_chatter, NULL);

	if (pub == NULL || sub == NULL) {
		LOG_ERR("create publisher/subscription failed");
		return -1;
	}

	for (;;) {
		ret = mros_z_publish_string(pub, "Hello mros-z (C API)");
		if (ret != 0) {
			LOG_WRN("publish failed: %d", ret);
		}
		k_sleep(K_SECONDS(1));
	}

	return 0;
}
