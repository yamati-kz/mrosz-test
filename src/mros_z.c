/*
 * mros-z 本体（スタブ）
 *
 * TODO(#5): 試作 zenoh_zephyr_litex の以下の処理をここへ移植する。
 *   - zephyr_ws/app/common/src/rmw_zenoh_compat.c
 *       keyexpr の組み立て / liveliness token / attachment
 *   - zephyr_ws/app/ros2_pub, ros2_sub の main.c
 *       z_open / Publisher / Subscriber の呼び出し
 *   - zephyr_ws/app/common/src/atomic_shim.c
 * いまは API の形と、サンプルのビルドが通ることだけを確認するための仮実装。
 */
#include <errno.h>

#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>

#include <mros_z/mros_z.h>

LOG_MODULE_REGISTER(mros_z, CONFIG_MROS_Z_LOG_LEVEL);

int mros_z_init(const char *locator)
{
	if (locator == NULL) {
		locator = CONFIG_MROS_Z_LOCATOR;
	}

	LOG_WRN("mros_z_init(%s): not implemented yet (stub)", locator);
	return -ENOSYS;
}

void mros_z_fini(void)
{
}

mros_z_publisher_t *mros_z_create_publisher_string(const char *topic)
{
	LOG_WRN("create_publisher_string(%s): not implemented yet (stub)", topic);
	return NULL;
}

int mros_z_publish_string(mros_z_publisher_t *pub, const char *data)
{
	ARG_UNUSED(pub);
	ARG_UNUSED(data);
	return -ENOSYS;
}

mros_z_subscription_t *mros_z_create_subscription_string(const char *topic,
							 mros_z_string_cb_t cb,
							 void *user_data)
{
	ARG_UNUSED(cb);
	ARG_UNUSED(user_data);
	LOG_WRN("create_subscription_string(%s): not implemented yet (stub)", topic);
	return NULL;
}
