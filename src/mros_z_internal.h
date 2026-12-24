/*
 * mros-z の内部用ヘッダ（機能ごとのソースファイルが共有する）
 *
 * ソースは、使う機能の分だけリンクされるように分けている。
 *   mros_z_core.c         セッション、ノードの liveliness token、終了処理（必ずリンクされる）
 *   mros_z_publisher.c    Publisher（CONFIG_MROS_Z_PUBLISHER）
 *   mros_z_subscription.c Subscription（CONFIG_MROS_Z_SUBSCRIPTION）
 *   mros_z_string.c       std_msgs/String の C API（*_string を使ったときだけリンクされる）
 *   mros_z_service.c      Service Server（CONFIG_MROS_Z_SERVICE）
 *   mros_z_client.c       Service Client（CONFIG_MROS_Z_CLIENT）
 * 機能の間では、関数ポインタで呼ぶ（mros_z_register_fini）。core から各機能の関数を直接呼ぶと、
 * 使わない機能（と zenoh-pico のその部分）までリンクされるため。
 */
#ifndef MROS_Z_INTERNAL_H_
#define MROS_Z_INTERNAL_H_

#include <stdbool.h>
#include <stddef.h>

#include <zenoh-pico.h>
#include <zephyr/kernel.h>

#include <mros_z/mros_z.h>

#define MROS_Z_NODE_ID 0
#define MROS_Z_KEYEXPR_LEN 192
#define MROS_Z_LIVELINESS_LEN 512

struct mros_z_core {
	bool opened;
	z_owned_session_t session;
	z_owned_liveliness_token_t node_token;
	char zid[64];
	int next_entity_id; /* MROS_Z_NODE_ID (0) とは別に 1 から振る */
};

extern struct mros_z_core mros_z_core;

/* Service と Client の保持スロットを、zenoh のスレッドと spin のスレッドから触るときのロック */
extern struct k_mutex mros_z_slot_lock;

/* "chatter" / "/chatter" -> "<domain>/chatter/<type>/<hash>" */
int mros_z_build_data_keyexpr(char *buf, size_t len, const char *topic, const char *type_name,
			      const char *type_hash);

/* mros_z_fini() で呼ぶ、機能ごとの終了処理。各機能は、最初の create のときに 1 回だけ登録する */
typedef void (*mros_z_fini_fn)(void);
void mros_z_register_fini(mros_z_fini_fn fn);

/*
 * 宣言（liveliness token、Publisher など）の送信が TX_FAILED（-100）で失敗したときに、待って繰り返すか。
 * TCP の送信が途中で切れる問題は、mros_z_zenoh_hooks.c で直した。これは、ほかの理由の失敗への備え。
 * zenoh-pico は、失敗した宣言を取り消して返すので、同じ宣言をもう一度送ってよい。
 * attempt は 0 から数える。繰り返すときは、ログを出して待ってから true を返す。
 */
#define MROS_Z_TX_RETRIES 5
bool mros_z_should_retry(int zret, int attempt, const char *what);

/* Publisher と Subscription の QoS の確認（対応していない QoS は、黙って変えずに失敗させる） */
bool mros_z_qos_is_supported(const mros_z_qos_t *qos, const char *topic);

/* mros_z_string.c が使う、Publisher / Subscription の内部の入口 */
#if defined(CONFIG_MROS_Z_PUBLISHER)
int mros_z_publish_payload(mros_z_publisher_t *pub, z_owned_bytes_t *payload);
bool mros_z_publisher_is_used(const mros_z_publisher_t *pub);
#endif
#if defined(CONFIG_MROS_Z_SUBSCRIPTION)
mros_z_subscription_t *mros_z_create_subscription_closure(const char *topic, const char *type_name,
							  const char *type_hash,
							  const mros_z_qos_t *qos,
							  void (*handler)(z_loaned_sample_t *,
									  void *),
							  void *cb, void *user_data);
/* handler の arg から、作るときに渡した cb と user_data を取り出す */
void *mros_z_subscription_cb(const mros_z_subscription_t *sub);
void *mros_z_subscription_user_data(const mros_z_subscription_t *sub);
#endif

extern const mros_z_qos_t mros_z_default_pub_qos;
extern const mros_z_qos_t mros_z_default_sub_qos;

#endif /* MROS_Z_INTERNAL_H_ */
