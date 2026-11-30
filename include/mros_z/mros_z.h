/*
 * mros-z public API (#5: String の Topic のみ)
 *
 * 現時点では API の形だけを定義しており、実装 (src/mros_z.c) はスタブです。
 * 試作 zenoh_zephyr_litex の ros2_pub / ros2_sub の処理を移植して実装します。
 */
#ifndef MROS_Z_MROS_Z_H_
#define MROS_Z_MROS_Z_H_

#ifdef __cplusplus
extern "C" {
#endif

typedef struct mros_z_publisher mros_z_publisher_t;
typedef struct mros_z_subscription mros_z_subscription_t;

/** std_msgs/msg/String を受信したときに呼ばれるコールバック */
typedef void (*mros_z_string_cb_t)(const char *data, void *user_data);

/**
 * @brief Zenoh セッションを開く (client モード)
 * @param locator ルータの locator (例: "tcp/192.168.11.2:7447")。
 *                NULL なら CONFIG_MROS_Z_LOCATOR を使う。
 * @return 0 なら成功、負なら -errno
 */
int mros_z_init(const char *locator);

/** セッションを閉じる */
void mros_z_fini(void);

/** std_msgs/msg/String の Publisher を作る。失敗時は NULL */
mros_z_publisher_t *mros_z_create_publisher_string(const char *topic);

/** String を publish する。0 なら成功、負なら -errno */
int mros_z_publish_string(mros_z_publisher_t *pub, const char *data);

/** std_msgs/msg/String の Subscription を作る。失敗時は NULL */
mros_z_subscription_t *mros_z_create_subscription_string(const char *topic,
							 mros_z_string_cb_t cb,
							 void *user_data);

#ifdef __cplusplus
}
#endif

#endif /* MROS_Z_MROS_Z_H_ */
