/*
 * mros-z public API (#5: String の Topic のみ)
 *
 * スレッドセーフではない。mros_z_init と create_* は 1 つのスレッドから順に呼ぶこと。
 */
#ifndef MROS_Z_MROS_Z_H_
#define MROS_Z_MROS_Z_H_

#include <stddef.h>
#include <stdint.h>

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

/*
 * 型に依存しない API (#msg-types)
 * cdr は、先頭に 4 バイトのカプセル化ヘッダ (00 01 00 00) を含む CDR のバイト列。
 * 型名は "geometry_msgs::msg::dds_::Twist_"、型ハッシュは "RIHS01_..." の形式。
 */

/** CDR のバイト列を受信したときに呼ばれるコールバック（zenoh の受信スレッドから呼ばれる） */
typedef void (*mros_z_raw_cb_t)(const uint8_t *cdr, size_t len, void *user_data);

/** 任意の型の Publisher を作る。失敗時は NULL */
mros_z_publisher_t *mros_z_create_publisher_raw(const char *topic, const char *type_name,
						const char *type_hash);

/** CDR のバイト列を publish する。0 なら成功、負なら -errno */
int mros_z_publish_raw(mros_z_publisher_t *pub, const uint8_t *cdr, size_t len);

/** 任意の型の Subscription を作る。失敗時は NULL */
mros_z_subscription_t *mros_z_create_subscription_raw(const char *topic, const char *type_name,
						      const char *type_hash, mros_z_raw_cb_t cb,
						      void *user_data);

#ifdef __cplusplus
}
#endif

#endif /* MROS_Z_MROS_Z_H_ */
