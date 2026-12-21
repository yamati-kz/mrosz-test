/*
 * std_msgs/msg/String の C API（mros_z_create_publisher_string など）
 *
 * rclcpp 互換のヘッダは raw の API を使うので、このファイルの関数は、C の API で String を
 * 使ったときだけリンクされる。
 */
#include <errno.h>

#include <zenoh-pico.h>
#include <zephyr/logging/log.h>

#include "mros_z_internal.h"
#include "rmw_zenoh_compat.h"

LOG_MODULE_DECLARE(mros_z, CONFIG_MROS_Z_LOG_LEVEL);

#define STRING_BUF_LEN 256

#if defined(CONFIG_MROS_Z_PUBLISHER)
mros_z_publisher_t *mros_z_create_publisher_string(const char *topic)
{
	return mros_z_create_publisher_qos(topic, RMW_ZENOH_STRING_TYPE_NAME,
					   RMW_ZENOH_STRING_TYPE_HASH, &mros_z_default_pub_qos);
}

int mros_z_publish_string(mros_z_publisher_t *pub, const char *data)
{
	if (!mros_z_publisher_is_used(pub) || data == NULL) {
		return -EINVAL;
	}

	z_owned_bytes_t payload;
	int ret = rmw_zenoh_serialize_string_payload(&payload, data);

	if (ret < 0) {
		return ret;
	}
	return mros_z_publish_payload(pub, &payload);
}
#endif /* CONFIG_MROS_Z_PUBLISHER */

#if defined(CONFIG_MROS_Z_SUBSCRIPTION)
/* zenoh の受信スレッドから呼ばれる */
static void on_string_sample(z_loaned_sample_t *sample, void *arg)
{
	const mros_z_subscription_t *s = arg;
	char text[STRING_BUF_LEN];

	if (rmw_zenoh_deserialize_string_payload(z_sample_payload(sample), text, sizeof(text)) <
	    0) {
		LOG_ERR("unable to decode std_msgs/String payload");
		return;
	}
	((mros_z_string_cb_t)mros_z_subscription_cb(s))(text, mros_z_subscription_user_data(s));
}

mros_z_subscription_t *mros_z_create_subscription_string(const char *topic,
							 mros_z_string_cb_t cb,
							 void *user_data)
{
	return mros_z_create_subscription_closure(topic, RMW_ZENOH_STRING_TYPE_NAME,
						  RMW_ZENOH_STRING_TYPE_HASH,
						  &mros_z_default_sub_qos, on_string_sample,
						  (void *)cb, user_data);
}
#endif /* CONFIG_MROS_Z_SUBSCRIPTION */
