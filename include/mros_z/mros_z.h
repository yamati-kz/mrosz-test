/*
 * mros-z public API (#5: String の Topic、#msg-types: 任意の型の Topic、#11: Service Server と Client)
 *
 * mros_z_init と create_* はスレッドセーフではない。1 つのスレッドから順に呼ぶこと。
 * publish は、複数のスレッドから呼んでよい。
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

/** Topic の QoS。値の意味は ROS 2 と同じ（数値も rmw の定義に合わせている） */
typedef enum { MROS_Z_RELIABLE = 1, MROS_Z_BEST_EFFORT = 2 } mros_z_reliability_t;
typedef enum { MROS_Z_TRANSIENT_LOCAL = 1, MROS_Z_VOLATILE = 2 } mros_z_durability_t;
typedef enum { MROS_Z_KEEP_LAST = 1, MROS_Z_KEEP_ALL = 2 } mros_z_history_t;

typedef struct {
	mros_z_reliability_t reliability;
	mros_z_durability_t durability; /* TRANSIENT_LOCAL には CONFIG_MROS_Z_TRANSIENT_LOCAL=y が必要 */
	mros_z_history_t history;
	/* 受信キューは呼び出し側が持つ。ここでは、相手への通知と、TRANSIENT_LOCAL で残す数に使う */
	size_t depth;
} mros_z_qos_t;

/** QoS を指定して、任意の型の Publisher を作る。失敗時（対応していない QoS を含む）は NULL */
mros_z_publisher_t *mros_z_create_publisher_qos(const char *topic, const char *type_name,
						const char *type_hash, const mros_z_qos_t *qos);

/** QoS を指定して、任意の型の Subscription を作る。失敗時（対応していない QoS を含む）は NULL */
mros_z_subscription_t *mros_z_create_subscription_qos(const char *topic, const char *type_name,
						      const char *type_hash,
						      const mros_z_qos_t *qos, mros_z_raw_cb_t cb,
						      void *user_data);

/** 任意の型の Publisher を、既定の QoS（reliable、volatile、keep last 7）で作る。失敗時は NULL */
mros_z_publisher_t *mros_z_create_publisher_raw(const char *topic, const char *type_name,
						const char *type_hash);

/** CDR のバイト列を publish する。0 なら成功、負なら -errno */
int mros_z_publish_raw(mros_z_publisher_t *pub, const uint8_t *cdr, size_t len);

/** 任意の型の Subscription を、既定の QoS（reliable、volatile、keep last 10）で作る。失敗時は NULL */
mros_z_subscription_t *mros_z_create_subscription_raw(const char *topic, const char *type_name,
						      const char *type_hash, mros_z_raw_cb_t cb,
						      void *user_data);

/**
 * fn(arg) を、固定のワーカースレッドで実行する（CONFIG_MROS_Z_THREADS。std::thread が使う、#30）。
 * 空きがなければ、空くまで待たせる。0 なら成功、待ちの列も一杯なら -EBUSY。
 */
int mros_z_thread_submit(void (*fn)(void *arg), void *arg);

/*
 * Service Server (#11)
 * ROS 2 の Service を、zenoh の queryable として提供する（rmw_zenoh 互換）。
 * request / cdr は、Request / Response メッセージの CDR のバイト列（先頭にカプセル化ヘッダを含む）。
 */
typedef struct mros_z_service mros_z_service_t;
typedef struct mros_z_request mros_z_request_t;

/**
 * Request を受信したときに呼ばれるコールバック（zenoh の受信スレッドから呼ばれる）。
 * request は、mros_z_service_respond_raw か mros_z_request_release のどちらかで、必ず 1 回返すこと。
 * コールバックの中で返さずに、別のスレッドで返してもよい。cdr はコールバックの中だけ有効。
 */
typedef void (*mros_z_request_cb_t)(mros_z_request_t *request, const uint8_t *cdr, size_t len,
				    void *user_data);

/** 任意の型の Service Server を作る。失敗時は NULL */
mros_z_service_t *mros_z_create_service_raw(const char *service, const char *type_name,
					    const char *type_hash, mros_z_request_cb_t cb,
					    void *user_data);

/** Response の CDR を返信して、request を解放する。0 なら成功、負なら -errno */
int mros_z_service_respond_raw(mros_z_request_t *request, const uint8_t *cdr, size_t len);

/** 返信せずに request を解放する（クライアント側はタイムアウトになる） */
void mros_z_request_release(mros_z_request_t *request);

/*
 * Service Client (#29 の土台)
 * ROS 2 の Service を、zenoh の query で呼び出す（rmw_zenoh 互換）。
 */
typedef struct mros_z_client mros_z_client_t;

/**
 * 呼び出しの結果が出たときに、呼び出し 1 回につき 1 回だけ呼ばれる。
 * cdr が NULL なら、Response がないまま終わった（Server がいない、時間切れなど）。
 * zenoh のスレッド（または mros_z_client_call_raw を呼んだスレッド）から、zenoh の内部の
 * ロックを持ったまま呼ばれることがあるので、中で mros-z / zenoh の API を呼ばないこと。
 */
typedef void (*mros_z_response_cb_t)(int64_t seq, const uint8_t *cdr, size_t len,
				     void *user_data);

/** 任意の型の Service Client を作る。失敗時は NULL */
mros_z_client_t *mros_z_create_client_raw(const char *service, const char *type_name,
					  const char *type_hash, mros_z_response_cb_t cb,
					  void *user_data);

/**
 * Request を送る。seq は呼び出し側が決める番号で、cb にそのまま渡る。
 * timeout_ms が 0 なら、zenoh の既定値（10 秒）。
 * 0 を返したときは、cb が必ず 1 回呼ばれる。負（-errno）のときは呼ばれない
 * （-EBUSY は、結果待ちが CONFIG_MROS_Z_MAX_PENDING_CALLS 個ある）。
 */
int mros_z_client_call_raw(mros_z_client_t *client, int64_t seq, const uint8_t *cdr, size_t len,
			   uint32_t timeout_ms);

/**
 * Service Server がいるかを返す。いなければ、現れるのを最長 wait_ms まで待つ。
 * 1 ならいる、0 ならいない、負なら -errno。
 * Server の出入りは Client を作ったときから通知で受け取っているので、呼んでも通信はしない。
 */
int mros_z_client_server_is_ready(mros_z_client_t *client, uint32_t wait_ms);

#ifdef __cplusplus
}
#endif

#endif /* MROS_Z_MROS_Z_H_ */
