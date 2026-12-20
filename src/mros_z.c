/*
 * mros-z 本体 (#5: String の Topic のみ / client モード)
 *
 * 試作 zenoh_zephyr_litex の ros2_pub / ros2_sub の処理を、ライブラリとして切り出した。
 * 呼び出しの流れは試作と同じ:
 *   z_open -> read/lease タスク開始 -> ノードの liveliness token
 *   -> (Publisher / Subscription ごとに) liveliness token + declare
 *
 * 注意:
 *  - スレッドセーフではない。init / create_* は 1 つのスレッドから順に呼ぶこと
 *  - Publisher / Subscription の個数は Kconfig の上限まで（malloc は使わない）
 */
#include <errno.h>
#include <stdbool.h>
#include <string.h>

#include <zenoh-pico.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>
#if defined(CONFIG_MROS_Z_WAIT_NETWORK)
#include "mros_z-platform.h"
#endif

#include <mros_z/mros_z.h>

#include "rmw_zenoh_compat.h"
#if defined(CONFIG_MROS_Z_SCOUTING_ANSWER)
#include "mros_z_scout.h"
#endif

LOG_MODULE_REGISTER(mros_z, CONFIG_MROS_Z_LOG_LEVEL);

#define NODE_ID 0
#define KEYEXPR_LEN 192
#define LIVELINESS_LEN 512
#define STRING_BUF_LEN 256
/* 同じ名前の Service Server を、同時に覚える数 */
#define MAX_WATCHED_SERVERS 4

struct mros_z_publisher {
	bool used;
	char keyexpr[KEYEXPR_LEN];
	z_owned_liveliness_token_t token;
	z_owned_publisher_t pub;
#if defined(CONFIG_MROS_Z_TRANSIENT_LOCAL)
	bool advanced; /* true なら adv_pub を使う（transient_local） */
	ze_owned_advanced_publisher_t adv_pub;
#endif
	uint8_t gid[16];
	int64_t seq;
	struct k_mutex lock; /* 複数のスレッドから publish しても、seq の順に送る */
};

struct mros_z_subscription {
	bool used;
	char keyexpr[KEYEXPR_LEN];
	z_owned_liveliness_token_t token;
	z_owned_subscriber_t sub;
#if defined(CONFIG_MROS_Z_TRANSIENT_LOCAL)
	bool advanced; /* true なら adv_sub を使う（transient_local） */
	ze_owned_advanced_subscriber_t adv_sub;
#endif
	mros_z_string_cb_t cb;
	mros_z_raw_cb_t raw_cb;
	void *user_data;
};

struct mros_z_service {
	bool used;
	char keyexpr[KEYEXPR_LEN];
	z_owned_liveliness_token_t token;
	z_owned_queryable_t queryable;
	mros_z_request_cb_t cb;
	void *user_data;
};

/* Request は、届いてから返信するまで保持する。zenoh のスレッドと spin のスレッドから触る */
struct mros_z_request {
	bool used;
	z_owned_query_t query;
	int64_t seq;
	uint8_t gid[16];
};

struct mros_z_client {
	bool used;
	char keyexpr[KEYEXPR_LEN];
	z_owned_liveliness_token_t token;
	uint8_t gid[16];
	mros_z_response_cb_t cb;
	void *user_data;
	/* Server の出入りは、liveliness の Subscriber で受け取る */
	z_owned_subscriber_t server_watch;
	struct k_sem server_sem;
	uint32_t servers[MAX_WATCHED_SERVERS]; /* token の key expression のハッシュ。0 は空き */
};

/* 送ってから、zenoh が query を終えるまで保持する */
struct mros_z_call {
	bool used;
	bool replied;
	struct mros_z_client *client;
	int64_t seq;
};

static K_MUTEX_DEFINE(request_lock);

static struct {
	bool opened;
	z_owned_session_t session;
	z_owned_liveliness_token_t node_token;
	char zid[64];
	int next_entity_id; /* NODE_ID (0) とは別に 1 から振る */
	struct mros_z_publisher pubs[CONFIG_MROS_Z_MAX_PUBLISHERS];
	struct mros_z_subscription subs[CONFIG_MROS_Z_MAX_SUBSCRIPTIONS];
	struct mros_z_service services[CONFIG_MROS_Z_MAX_SERVICES];
	struct mros_z_request requests[CONFIG_MROS_Z_MAX_PENDING_REQUESTS];
	struct mros_z_client clients[CONFIG_MROS_Z_MAX_CLIENTS];
	struct mros_z_call calls[CONFIG_MROS_Z_MAX_PENDING_CALLS];
} g;

/* "chatter" / "/chatter" -> "<domain>/chatter/<type>/<hash>" */
static int build_data_keyexpr(char *buf, size_t len, const char *topic, const char *type_name,
			      const char *type_hash)
{
	if (topic[0] == '/') {
		topic++;
	}
	int ret = snprintk(buf, len, "%d/%s/%s/%s", RMW_ZENOH_DOMAIN_ID, topic, type_name,
			   type_hash);

	return (ret < 0 || (size_t)ret >= len) ? -ENOMEM : 0;
}

int mros_z_init(const char *locator)
{
	if (g.opened) {
		return -EALREADY;
	}
#if defined(CONFIG_MROS_Z_WAIT_NETWORK)
	int net_ret = mros_z_platform_network_connect();

	if (net_ret != 0) {
		return net_ret;
	}
#endif
	if (locator == NULL) {
		locator = CONFIG_MROS_Z_LOCATOR;
	}

#if defined(CONFIG_MROS_Z_MODE_PEER)
	const bool scouting = false;
#else
	/* locator が空の client は、マルチキャストの scouting でルータか peer を探す */
	const bool scouting = (locator[0] == '\0');
#endif
	const int64_t start_ms = k_uptime_get();
	uint32_t rounds = 0;
	z_result_t zret;

	do {
		z_owned_config_t config;

		z_config_default(&config);
#if defined(CONFIG_MROS_Z_MODE_PEER)
		/* ルータなしで、ほかのボードからの接続を待つ。つなぐ側は client にする（peer は切断後に再接続しない） */
		BUILD_ASSERT(sizeof(CONFIG_MROS_Z_LISTEN_LOCATOR) > 1,
			     "CONFIG_MROS_Z_MODE_PEER needs CONFIG_MROS_Z_LISTEN_LOCATOR");
		zp_config_insert(z_loan_mut(config), Z_CONFIG_MODE_KEY, "peer");
		LOG_INF("listen: %s", CONFIG_MROS_Z_LISTEN_LOCATOR);
		zp_config_insert(z_loan_mut(config), Z_CONFIG_LISTEN_KEY, CONFIG_MROS_Z_LISTEN_LOCATOR);
#else
		zp_config_insert(z_loan_mut(config), Z_CONFIG_MODE_KEY, "client");
#endif
#if CONFIG_MROS_Z_CONNECT_TIMEOUT_MS != 0
		zp_config_insert(z_loan_mut(config), Z_CONFIG_CONNECT_TIMEOUT_KEY,
				 STRINGIFY(CONFIG_MROS_Z_CONNECT_TIMEOUT_MS));
#endif
		if (locator[0] != '\0') {
			if (rounds == 0) {
				LOG_INF("locator: %s", locator);
			}
			zp_config_insert(z_loan_mut(config), Z_CONFIG_CONNECT_KEY, locator);
		} else if (scouting) {
			zp_config_insert(z_loan_mut(config), Z_CONFIG_SCOUTING_TIMEOUT_KEY,
					 STRINGIFY(CONFIG_MROS_Z_SCOUTING_TIMEOUT_MS));
			zp_config_insert(z_loan_mut(config), Z_CONFIG_SCOUTING_WHAT_KEY,
					 STRINGIFY(CONFIG_MROS_Z_SCOUTING_WHAT));
			if (rounds == 0) {
				LOG_INF("no locator: scouting (what %d, %d ms)", CONFIG_MROS_Z_SCOUTING_WHAT,
					CONFIG_MROS_Z_SCOUTING_TIMEOUT_MS);
			}
		}

		if (rounds == 0) {
			LOG_INF("opening zenoh session...");
		}
		zret = z_open(&g.session, z_move(config), NULL);
		rounds++;
		/* scouting は 1 回で終わり、CONNECT_TIMEOUT が効かないので、ここで繰り返す */
	} while (zret == _Z_ERR_SCOUT_NO_RESULTS && CONFIG_MROS_Z_CONNECT_TIMEOUT_MS != 0 &&
		 (CONFIG_MROS_Z_CONNECT_TIMEOUT_MS < 0 ||
		  k_uptime_get() - start_ms < CONFIG_MROS_Z_CONNECT_TIMEOUT_MS));

	if (zret < 0) {
		if (zret == _Z_ERR_SCOUT_NO_RESULTS) {
			LOG_ERR("scouting found nothing (%u round(s))", rounds);
		}
		LOG_ERR("unable to open session (zenoh err %d)", (int)zret);
		return -EIO;
	}
	if (scouting) {
		LOG_INF("found by scouting after %u round(s)", rounds);
	}

#if defined(CONFIG_MROS_Z_RANDOM_ENTITY_ID)
	/*
	 * 公開 API が無いので、セッションの内部の値を直接変える（zenoh-pico 1.10.2）。
	 * 番号が 1 から始まると、listen 側に残った前回のトークンと衝突し、再起動後につながらない。
	 */
	_Z_RC_IN_VAL(z_loan(g.session))->_entity_id = (z_random_u32() & 0x3fffffffU) | 0x10000U;
	LOG_INF("first entity id: %u", _Z_RC_IN_VAL(z_loan(g.session))->_entity_id);
#endif

	zp_start_read_task(z_loan_mut(g.session), NULL);
	zp_start_lease_task(z_loan_mut(g.session), NULL);
#if defined(CONFIG_MROS_Z_SCOUTING_ANSWER)
	mros_z_scout_answer_start(z_loan(g.session));
#endif

	int ret = rmw_zenoh_zid_to_str(z_loan(g.session), g.zid, sizeof(g.zid));

	if (ret < 0) {
		LOG_ERR("unable to stringify session zid");
		goto fail;
	}
	LOG_INF("session zid: %s", g.zid);

	char node_lv[LIVELINESS_LEN];

	ret = rmw_zenoh_build_node_liveliness(node_lv, sizeof(node_lv), g.zid, NODE_ID,
					      CONFIG_MROS_Z_NODE_NAME);
	if (ret < 0) {
		LOG_ERR("unable to build node liveliness keyexpr");
		goto fail;
	}
	if (rmw_zenoh_declare_liveliness_token(z_loan(g.session), node_lv, &g.node_token) < 0) {
		LOG_ERR("unable to declare node liveliness token");
		ret = -EIO;
		goto fail;
	}
	LOG_INF("node token: %s", node_lv);

	g.next_entity_id = 1;
	g.opened = true;
	return 0;

fail:
	z_drop(z_move(g.session));
	return ret;
}

static void undeclare_publisher(struct mros_z_publisher *p)
{
#if defined(CONFIG_MROS_Z_TRANSIENT_LOCAL)
	if (p->advanced) {
		z_drop(z_move(p->adv_pub));
		return;
	}
#endif
	z_drop(z_move(p->pub));
}

static void undeclare_subscription(struct mros_z_subscription *s)
{
#if defined(CONFIG_MROS_Z_TRANSIENT_LOCAL)
	if (s->advanced) {
		z_drop(z_move(s->adv_sub));
		return;
	}
#endif
	z_drop(z_move(s->sub));
}

void mros_z_fini(void)
{
	if (!g.opened) {
		return;
	}

	for (int i = 0; i < CONFIG_MROS_Z_MAX_PUBLISHERS; i++) {
		if (g.pubs[i].used) {
			undeclare_publisher(&g.pubs[i]);
			z_drop(z_move(g.pubs[i].token));
		}
	}
	for (int i = 0; i < CONFIG_MROS_Z_MAX_SUBSCRIPTIONS; i++) {
		if (g.subs[i].used) {
			undeclare_subscription(&g.subs[i]);
			z_drop(z_move(g.subs[i].token));
		}
	}
	for (int i = 0; i < CONFIG_MROS_Z_MAX_SERVICES; i++) {
		if (g.services[i].used) {
			z_drop(z_move(g.services[i].queryable));
			z_drop(z_move(g.services[i].token));
		}
	}
	for (int i = 0; i < CONFIG_MROS_Z_MAX_PENDING_REQUESTS; i++) {
		if (g.requests[i].used) {
			z_drop(z_move(g.requests[i].query));
		}
	}
	for (int i = 0; i < CONFIG_MROS_Z_MAX_CLIENTS; i++) {
		if (g.clients[i].used) {
			z_drop(z_move(g.clients[i].server_watch));
			z_drop(z_move(g.clients[i].token));
		}
	}
	z_drop(z_move(g.node_token));
	z_drop(z_move(g.session));

	memset(&g, 0, sizeof(g));
}

static const mros_z_qos_t default_pub_qos = {MROS_Z_RELIABLE, MROS_Z_VOLATILE, MROS_Z_KEEP_LAST, 7};
static const mros_z_qos_t default_sub_qos = {MROS_Z_RELIABLE, MROS_Z_VOLATILE, MROS_Z_KEEP_LAST, 10};

/* 対応していない QoS は、黙って変えずに失敗させる */
static bool qos_is_supported(const mros_z_qos_t *qos, const char *topic)
{
	if ((qos->reliability != MROS_Z_RELIABLE && qos->reliability != MROS_Z_BEST_EFFORT) ||
	    (qos->durability != MROS_Z_VOLATILE && qos->durability != MROS_Z_TRANSIENT_LOCAL) ||
	    (qos->history != MROS_Z_KEEP_LAST && qos->history != MROS_Z_KEEP_ALL) ||
	    qos->depth == 0) {
		LOG_ERR("invalid QoS: %s", topic);
		return false;
	}
	if (qos->durability == MROS_Z_TRANSIENT_LOCAL &&
	    !IS_ENABLED(CONFIG_MROS_Z_TRANSIENT_LOCAL)) {
		LOG_ERR("transient_local needs CONFIG_MROS_Z_TRANSIENT_LOCAL=y: %s", topic);
		return false;
	}
	return true;
}

/* rmw_zenoh の PublisherData::make と同じ設定にする */
static int declare_publisher(struct mros_z_publisher *p, const z_loaned_keyexpr_t *ke,
			     const z_publisher_options_t *pub_opts, const mros_z_qos_t *qos)
{
#if defined(CONFIG_MROS_Z_TRANSIENT_LOCAL)
	p->advanced = qos->durability == MROS_Z_TRANSIENT_LOCAL;
	if (p->advanced) {
		ze_advanced_publisher_options_t opts;

		ze_advanced_publisher_options_default(&opts);
		opts.publisher_options = *pub_opts;
		opts.publisher_detection = true;
		ze_advanced_publisher_cache_options_default(&opts.cache);
		opts.cache.is_enabled = true;
		opts.cache.max_samples = qos->depth;
		if (qos->reliability == MROS_Z_RELIABLE) {
			opts.sample_miss_detection.is_enabled = true;
			opts.sample_miss_detection.heartbeat_mode =
				ZE_ADVANCED_PUBLISHER_HEARTBEAT_MODE_SPORADIC;
			opts.sample_miss_detection.heartbeat_period_ms = 500;
		}
		return ze_declare_advanced_publisher(z_loan(g.session), &p->adv_pub, ke, &opts);
	}
#else
	ARG_UNUSED(qos);
#endif
	return z_declare_publisher(z_loan(g.session), &p->pub, ke, pub_opts);
}

/* rmw_zenoh の SubscriptionData::init に合わせる（subscriber_detection を除く） */
static int declare_subscription(struct mros_z_subscription *s, const z_loaned_keyexpr_t *ke,
				z_owned_closure_sample_t *closure, const mros_z_qos_t *qos)
{
#if defined(CONFIG_MROS_Z_TRANSIENT_LOCAL)
	s->advanced = qos->durability == MROS_Z_TRANSIENT_LOCAL;
	if (s->advanced) {
		ze_advanced_subscriber_options_t opts;

		ze_advanced_subscriber_options_default(&opts);
		/*
		 * rmw_zenoh と違い、subscriber_detection は使わない。zenoh-pico 1.10.2 では、
		 * このトークンの宣言（購読者の mutex → セッションの mutex）と、受信スレッドの
		 * 問い合わせの終了処理（セッションの mutex → 購読者の mutex）が重なると、
		 * デッドロックする（実機で確認）。過去分の受け取りには要らない。
		 */
		opts.subscriber_detection = false;
		ze_advanced_subscriber_history_options_default(&opts.history);
		opts.history.is_enabled = true;
		opts.history.detect_late_publishers = true;
		opts.history.max_samples = qos->depth;
		if (qos->reliability == MROS_Z_RELIABLE) {
			ze_advanced_subscriber_recovery_options_default(&opts.recovery);
			opts.recovery.is_enabled = true;
			/* Publisher の heartbeat で、最後のメッセージの欠落に気づく */
			opts.recovery.last_sample_miss_detection.is_enabled = true;
			opts.recovery.last_sample_miss_detection.periodic_queries_period_ms = 0;
		}
		return ze_declare_advanced_subscriber(z_loan(g.session), &s->adv_sub, ke,
						      z_move(*closure), &opts);
	}
#else
	ARG_UNUSED(qos);
#endif
	return z_declare_subscriber(z_loan(g.session), &s->sub, ke, z_move(*closure), NULL);
}

static mros_z_publisher_t *create_publisher(const char *topic, const char *type_name,
					   const char *type_hash, const mros_z_qos_t *qos)
{
	if (!g.opened || topic == NULL || !qos_is_supported(qos, topic)) {
		return NULL;
	}

	struct mros_z_publisher *p = NULL;

	for (int i = 0; i < CONFIG_MROS_Z_MAX_PUBLISHERS; i++) {
		if (!g.pubs[i].used) {
			p = &g.pubs[i];
			break;
		}
	}
	if (p == NULL) {
		LOG_ERR("too many publishers (CONFIG_MROS_Z_MAX_PUBLISHERS)");
		return NULL;
	}

	int id = g.next_entity_id;
	char lv[LIVELINESS_LEN];

	if (build_data_keyexpr(p->keyexpr, sizeof(p->keyexpr), topic, type_name, type_hash) < 0 ||
	    rmw_zenoh_build_pub_liveliness(lv, sizeof(lv), g.zid, NODE_ID, id,
					   CONFIG_MROS_Z_NODE_NAME, topic,
					   type_name, type_hash, qos) < 0) {
		LOG_ERR("topic name too long: %s", topic);
		return NULL;
	}

	if (rmw_zenoh_declare_liveliness_token(z_loan(g.session), lv, &p->token) < 0) {
		LOG_ERR("unable to declare publisher liveliness token");
		return NULL;
	}

	z_view_keyexpr_t ke;

	z_view_keyexpr_from_str_unchecked(&ke, p->keyexpr);

	/*
	 * zenoh-pico の publish は、既定（DROP）では、別のスレッドが送信中だと
	 * 待たずに捨てる。reliable では、送信を待つ。best_effort では捨てる。
	 */
	z_publisher_options_t pub_opts;

	z_publisher_options_default(&pub_opts);
	if (qos->reliability == MROS_Z_BEST_EFFORT) {
		pub_opts.congestion_control = Z_CONGESTION_CONTROL_DROP;
		pub_opts.reliability = Z_RELIABILITY_BEST_EFFORT;
	} else {
		pub_opts.congestion_control = Z_CONGESTION_CONTROL_BLOCK;
	}
	if (declare_publisher(p, z_loan(ke), &pub_opts, qos) < 0) {
		LOG_ERR("unable to declare publisher");
		z_drop(z_move(p->token));
		return NULL;
	}

	rmw_zenoh_fill_gid(p->gid, z_loan(g.session), (uint32_t)id);
	p->seq = 0;
	k_mutex_init(&p->lock);
	p->used = true;
	g.next_entity_id++;

	LOG_INF("publisher: %s", p->keyexpr);
	return p;
}

static int publish_payload_locked(mros_z_publisher_t *pub, z_owned_bytes_t *payload)
{
	z_owned_bytes_t attachment;
	z_owned_encoding_t encoding;
	int ret;

	ret = rmw_zenoh_build_attachment(&attachment, pub->seq, rmw_zenoh_now_ns(), pub->gid);
	if (ret < 0) {
		z_drop(z_move(*payload));
		return ret;
	}
	ret = rmw_zenoh_make_cdr_encoding(&encoding);
	if (ret < 0) {
		z_drop(z_move(*payload));
		z_drop(z_move(attachment));
		return ret;
	}

	z_publisher_put_options_t opts;

	z_publisher_put_options_default(&opts);
	opts.encoding = z_move(encoding);
	opts.attachment = z_move(attachment);

#if defined(CONFIG_MROS_Z_TRANSIENT_LOCAL)
	if (pub->advanced) {
		ze_advanced_publisher_put_options_t adv_opts;

		ze_advanced_publisher_put_options_default(&adv_opts);
		adv_opts.put_options = opts;
		ret = ze_advanced_publisher_put(z_loan(pub->adv_pub), z_move(*payload), &adv_opts);
	} else
#endif
	{
		ret = z_publisher_put(z_loan(pub->pub), z_move(*payload), &opts);
	}
	if (ret < 0) {
		/* zenoh-pico のエラーコード（utils/result.h）を残す。-98 NO_SPACE、-100 TX_FAILED など */
		printk("[WARN] [mros_z]: z_publisher_put failed: zenoh err %d\n", ret);
		return -EIO;
	}
	pub->seq++;
	return 0;
}

static int publish_payload(mros_z_publisher_t *pub, z_owned_bytes_t *payload)
{
	k_mutex_lock(&pub->lock, K_FOREVER);
	int ret = publish_payload_locked(pub, payload);

	k_mutex_unlock(&pub->lock);
	return ret;
}

int mros_z_publish_string(mros_z_publisher_t *pub, const char *data)
{
	if (pub == NULL || !pub->used || data == NULL) {
		return -EINVAL;
	}

	z_owned_bytes_t payload;
	int ret = rmw_zenoh_serialize_string_payload(&payload, data);

	if (ret < 0) {
		return ret;
	}
	return publish_payload(pub, &payload);
}

int mros_z_publish_raw(mros_z_publisher_t *pub, const uint8_t *cdr, size_t len)
{
	if (pub == NULL || !pub->used || cdr == NULL || len < 4) {
		return -EINVAL;
	}

	z_owned_bytes_t payload;

	if (z_bytes_copy_from_buf(&payload, cdr, len) < 0) {
		return -ENOMEM;
	}
	return publish_payload(pub, &payload);
}

static void on_sample(z_loaned_sample_t *sample, void *arg)
{
	struct mros_z_subscription *s = arg;
	char text[STRING_BUF_LEN];

	if (s->raw_cb != NULL) {
		z_owned_slice_t slice;

		if (z_bytes_to_slice(z_sample_payload(sample), &slice) < 0) {
			LOG_ERR("unable to read the payload");
			return;
		}
		s->raw_cb(z_slice_data(z_loan(slice)), z_slice_len(z_loan(slice)), s->user_data);
		z_drop(z_move(slice));
		return;
	}

	if (rmw_zenoh_deserialize_string_payload(z_sample_payload(sample), text, sizeof(text)) <
	    0) {
		LOG_ERR("unable to decode std_msgs/String payload");
		return;
	}
	if (s->cb != NULL) {
		s->cb(text, s->user_data);
	}
}

static mros_z_subscription_t *create_subscription(const char *topic, const char *type_name,
						  const char *type_hash, mros_z_string_cb_t cb,
						  mros_z_raw_cb_t raw_cb, void *user_data,
						  const mros_z_qos_t *qos)
{
	if (!g.opened || topic == NULL || (cb == NULL && raw_cb == NULL) ||
	    !qos_is_supported(qos, topic)) {
		return NULL;
	}

	struct mros_z_subscription *s = NULL;

	for (int i = 0; i < CONFIG_MROS_Z_MAX_SUBSCRIPTIONS; i++) {
		if (!g.subs[i].used) {
			s = &g.subs[i];
			break;
		}
	}
	if (s == NULL) {
		LOG_ERR("too many subscriptions (CONFIG_MROS_Z_MAX_SUBSCRIPTIONS)");
		return NULL;
	}

	int id = g.next_entity_id;
	char lv[LIVELINESS_LEN];

	if (build_data_keyexpr(s->keyexpr, sizeof(s->keyexpr), topic, type_name, type_hash) < 0 ||
	    rmw_zenoh_build_sub_liveliness(lv, sizeof(lv), g.zid, NODE_ID, id,
					   CONFIG_MROS_Z_NODE_NAME, topic,
					   type_name, type_hash, qos) < 0) {
		LOG_ERR("topic name too long: %s", topic);
		return NULL;
	}

	if (rmw_zenoh_declare_liveliness_token(z_loan(g.session), lv, &s->token) < 0) {
		LOG_ERR("unable to declare subscription liveliness token");
		return NULL;
	}

	s->cb = cb;
	s->raw_cb = raw_cb;
	s->user_data = user_data;

	z_owned_closure_sample_t closure;
	z_view_keyexpr_t ke;

	z_closure(&closure, on_sample, NULL, s);
	z_view_keyexpr_from_str_unchecked(&ke, s->keyexpr);
	if (declare_subscription(s, z_loan(ke), &closure, qos) < 0) {
		LOG_ERR("unable to declare subscriber");
		z_drop(z_move(s->token));
		return NULL;
	}

	s->used = true;
	g.next_entity_id++;

	LOG_INF("subscription: %s", s->keyexpr);
	return s;
}

mros_z_publisher_t *mros_z_create_publisher_string(const char *topic)
{
	return create_publisher(topic, RMW_ZENOH_STRING_TYPE_NAME, RMW_ZENOH_STRING_TYPE_HASH,
				&default_pub_qos);
}

mros_z_publisher_t *mros_z_create_publisher_raw(const char *topic, const char *type_name,
						const char *type_hash)
{
	if (type_name == NULL || type_hash == NULL) {
		return NULL;
	}
	return create_publisher(topic, type_name, type_hash, &default_pub_qos);
}

mros_z_publisher_t *mros_z_create_publisher_qos(const char *topic, const char *type_name,
						const char *type_hash, const mros_z_qos_t *qos)
{
	if (type_name == NULL || type_hash == NULL || qos == NULL) {
		return NULL;
	}
	return create_publisher(topic, type_name, type_hash, qos);
}

mros_z_subscription_t *mros_z_create_subscription_string(const char *topic,
							 mros_z_string_cb_t cb,
							 void *user_data)
{
	return create_subscription(topic, RMW_ZENOH_STRING_TYPE_NAME,
				   RMW_ZENOH_STRING_TYPE_HASH, cb, NULL, user_data,
				   &default_sub_qos);
}

mros_z_subscription_t *mros_z_create_subscription_raw(const char *topic, const char *type_name,
						      const char *type_hash, mros_z_raw_cb_t cb,
						      void *user_data)
{
	if (type_name == NULL || type_hash == NULL) {
		return NULL;
	}
	return create_subscription(topic, type_name, type_hash, NULL, cb, user_data,
				   &default_sub_qos);
}

mros_z_subscription_t *mros_z_create_subscription_qos(const char *topic, const char *type_name,
						      const char *type_hash,
						      const mros_z_qos_t *qos, mros_z_raw_cb_t cb,
						      void *user_data)
{
	if (type_name == NULL || type_hash == NULL || qos == NULL) {
		return NULL;
	}
	return create_subscription(topic, type_name, type_hash, NULL, cb, user_data, qos);
}

/* ---- Service Server (#11) ---- */

static struct mros_z_request *request_alloc(void)
{
	struct mros_z_request *r = NULL;

	k_mutex_lock(&request_lock, K_FOREVER);
	for (int i = 0; i < CONFIG_MROS_Z_MAX_PENDING_REQUESTS; i++) {
		if (!g.requests[i].used) {
			r = &g.requests[i];
			r->used = true;
			break;
		}
	}
	k_mutex_unlock(&request_lock);
	return r;
}

/* query を解放して、スロットを空ける（query を drop すると、クライアントには応答の終わりが伝わる） */
void mros_z_request_release(mros_z_request_t *request)
{
	if (request == NULL) {
		return;
	}
	z_drop(z_move(request->query));

	k_mutex_lock(&request_lock, K_FOREVER);
	request->used = false;
	k_mutex_unlock(&request_lock);
}

/* zenoh の受信スレッドから呼ばれる */
static void on_query(z_loaned_query_t *query, void *arg)
{
	struct mros_z_service *svc = arg;
	struct mros_z_request *req = request_alloc();

	if (req == NULL) {
		LOG_WRN("too many pending requests (CONFIG_MROS_Z_MAX_PENDING_REQUESTS); dropped");
		return;
	}
	if (rmw_zenoh_parse_attachment(z_query_attachment(query), &req->seq, req->gid) < 0) {
		LOG_ERR("request has no valid attachment; dropped");
		k_mutex_lock(&request_lock, K_FOREVER);
		req->used = false;
		k_mutex_unlock(&request_lock);
		return;
	}
	if (z_query_clone(&req->query, query) < 0) {
		LOG_ERR("unable to keep the query; dropped");
		k_mutex_lock(&request_lock, K_FOREVER);
		req->used = false;
		k_mutex_unlock(&request_lock);
		return;
	}

	const z_loaned_bytes_t *payload = z_query_payload(query);
	z_owned_slice_t slice;

	if (payload == NULL || z_bytes_to_slice(payload, &slice) < 0) {
		LOG_ERR("request has no payload; dropped");
		mros_z_request_release(req);
		return;
	}
	svc->cb(req, z_slice_data(z_loan(slice)), z_slice_len(z_loan(slice)), svc->user_data);
	z_drop(z_move(slice));
}

mros_z_service_t *mros_z_create_service_raw(const char *service, const char *type_name,
					    const char *type_hash, mros_z_request_cb_t cb,
					    void *user_data)
{
	if (!g.opened || service == NULL || type_name == NULL || type_hash == NULL || cb == NULL) {
		return NULL;
	}

	struct mros_z_service *s = NULL;

	for (int i = 0; i < CONFIG_MROS_Z_MAX_SERVICES; i++) {
		if (!g.services[i].used) {
			s = &g.services[i];
			break;
		}
	}
	if (s == NULL) {
		LOG_ERR("too many services (CONFIG_MROS_Z_MAX_SERVICES)");
		return NULL;
	}

	int id = g.next_entity_id;
	char lv[LIVELINESS_LEN];

	if (build_data_keyexpr(s->keyexpr, sizeof(s->keyexpr), service, type_name, type_hash) < 0 ||
	    rmw_zenoh_build_service_liveliness(lv, sizeof(lv), g.zid, NODE_ID, id,
					       CONFIG_MROS_Z_NODE_NAME, service, type_name,
					       type_hash) < 0) {
		LOG_ERR("service name too long: %s", service);
		return NULL;
	}

	if (rmw_zenoh_declare_liveliness_token(z_loan(g.session), lv, &s->token) < 0) {
		LOG_ERR("unable to declare service liveliness token");
		return NULL;
	}

	s->cb = cb;
	s->user_data = user_data;

	z_owned_closure_query_t closure;
	z_view_keyexpr_t ke;
	z_queryable_options_t opts;

	z_closure(&closure, on_query, NULL, s);
	z_view_keyexpr_from_str_unchecked(&ke, s->keyexpr);
	z_queryable_options_default(&opts);
	opts.complete = true; /* rmw_zenoh のクライアントは ALL_COMPLETE で問い合わせる */
	if (z_declare_queryable(z_loan(g.session), &s->queryable, z_loan(ke), z_move(closure),
				&opts) < 0) {
		LOG_ERR("unable to declare queryable");
		z_drop(z_move(s->token));
		return NULL;
	}

	s->used = true;
	g.next_entity_id++;

	LOG_INF("service: %s", s->keyexpr);
	return s;
}

int mros_z_service_respond_raw(mros_z_request_t *request, const uint8_t *cdr, size_t len)
{
	if (request == NULL || !request->used || cdr == NULL || len < 4) {
		return -EINVAL;
	}

	z_owned_bytes_t payload;
	z_owned_bytes_t attachment;
	z_owned_encoding_t encoding;
	int ret;

	if (z_bytes_copy_from_buf(&payload, cdr, len) < 0) {
		ret = -ENOMEM;
		goto done;
	}
	/* 返信の attachment は、Request の seq と client の GID を、そのまま返す */
	ret = rmw_zenoh_build_attachment(&attachment, request->seq, rmw_zenoh_now_ns(),
					 request->gid);
	if (ret < 0) {
		z_drop(z_move(payload));
		goto done;
	}
	ret = rmw_zenoh_make_cdr_encoding(&encoding);
	if (ret < 0) {
		z_drop(z_move(payload));
		z_drop(z_move(attachment));
		goto done;
	}

	z_query_reply_options_t opts;

	z_query_reply_options_default(&opts);
	opts.encoding = z_move(encoding);
	opts.attachment = z_move(attachment);

	ret = z_query_reply(z_loan(request->query), z_query_keyexpr(z_loan(request->query)),
			    z_move(payload), &opts) < 0
		      ? -EIO
		      : 0;
done:
	mros_z_request_release(request);
	return ret;
}

/* ---- Service Client ---- */

/* zenoh の受信スレッドから呼ばれる */
static void on_reply(z_loaned_reply_t *reply, void *arg)
{
	struct mros_z_call *call = arg;

	if (!z_reply_is_ok(reply)) {
		LOG_WRN("service call returned an error reply");
		return;
	}
	if (call->replied) {
		return; /* Server が複数あるときは、最初の返事だけ使う */
	}

	const z_loaned_sample_t *sample = z_reply_ok(reply);
	z_owned_slice_t slice;

	if (z_bytes_to_slice(z_sample_payload(sample), &slice) < 0) {
		LOG_ERR("unable to read the response");
		return;
	}
	if (z_slice_len(z_loan(slice)) >= 4) {
		call->replied = true;
		call->client->cb(call->seq, z_slice_data(z_loan(slice)),
				 z_slice_len(z_loan(slice)), call->client->user_data);
	}
	z_drop(z_move(slice));
}

/* query が終わったときに、必ず 1 回呼ばれる（返事あり、なし、時間切れ、送信失敗） */
static void on_call_done(void *arg)
{
	struct mros_z_call *call = arg;

	if (!call->replied) {
		call->client->cb(call->seq, NULL, 0, call->client->user_data);
	}
	k_mutex_lock(&request_lock, K_FOREVER);
	call->used = false;
	k_mutex_unlock(&request_lock);
}

/* FNV-1a。0 は「空き」に使うので、避ける */
static uint32_t keyexpr_hash(const z_loaned_keyexpr_t *keyexpr)
{
	z_view_string_t str;
	uint32_t hash = 2166136261u;

	z_keyexpr_as_view_string(keyexpr, &str);
	for (size_t i = 0; i < z_string_len(z_loan(str)); i++) {
		hash = (hash ^ (uint8_t)z_string_data(z_loan(str))[i]) * 16777619u;
	}
	return hash != 0 ? hash : 1;
}

/* Service Server の liveliness token が現れた（PUT）、消えた（DELETE）。zenoh のスレッドから呼ばれる */
static void on_server_liveliness(z_loaned_sample_t *sample, void *arg)
{
	struct mros_z_client *c = arg;
	const uint32_t hash = keyexpr_hash(z_sample_keyexpr(sample));
	const bool alive = z_sample_kind(sample) == Z_SAMPLE_KIND_PUT;
	int found = -1;
	int empty = -1;

	k_mutex_lock(&request_lock, K_FOREVER);
	for (int i = 0; i < MAX_WATCHED_SERVERS; i++) {
		if (c->servers[i] == hash) {
			found = i;
		} else if (c->servers[i] == 0) {
			empty = i;
		}
	}
	if (alive && found < 0 && empty >= 0) {
		c->servers[empty] = hash;
	} else if (!alive && found >= 0) {
		c->servers[found] = 0;
	}
	k_mutex_unlock(&request_lock);

	if (alive) {
		k_sem_give(&c->server_sem);
	}
}

static bool server_known(struct mros_z_client *c)
{
	bool known = false;

	k_mutex_lock(&request_lock, K_FOREVER);
	for (int i = 0; i < MAX_WATCHED_SERVERS; i++) {
		known = known || c->servers[i] != 0;
	}
	k_mutex_unlock(&request_lock);
	return known;
}

mros_z_client_t *mros_z_create_client_raw(const char *service, const char *type_name,
					  const char *type_hash, mros_z_response_cb_t cb,
					  void *user_data)
{
	if (!g.opened || service == NULL || type_name == NULL || type_hash == NULL || cb == NULL) {
		return NULL;
	}

	struct mros_z_client *c = NULL;

	for (int i = 0; i < CONFIG_MROS_Z_MAX_CLIENTS; i++) {
		if (!g.clients[i].used) {
			c = &g.clients[i];
			break;
		}
	}
	if (c == NULL) {
		LOG_ERR("too many clients (CONFIG_MROS_Z_MAX_CLIENTS)");
		return NULL;
	}

	int id = g.next_entity_id;
	char lv[LIVELINESS_LEN];
	char server_query[LIVELINESS_LEN];

	if (build_data_keyexpr(c->keyexpr, sizeof(c->keyexpr), service, type_name, type_hash) < 0 ||
	    rmw_zenoh_build_client_liveliness(lv, sizeof(lv), g.zid, NODE_ID, id,
					      CONFIG_MROS_Z_NODE_NAME, service, type_name,
					      type_hash) < 0 ||
	    rmw_zenoh_build_service_server_query(server_query, sizeof(server_query), service,
						 type_name, type_hash) < 0) {
		LOG_ERR("service name too long: %s", service);
		return NULL;
	}

	if (rmw_zenoh_declare_liveliness_token(z_loan(g.session), lv, &c->token) < 0) {
		LOG_ERR("unable to declare client liveliness token");
		return NULL;
	}

	c->cb = cb;
	c->user_data = user_data;
	k_sem_init(&c->server_sem, 0, 1);
	memset(c->servers, 0, sizeof(c->servers));

	z_owned_closure_sample_t closure;
	z_view_keyexpr_t ke;
	z_liveliness_subscriber_options_t watch_opts;

	z_closure(&closure, on_server_liveliness, NULL, c);
	z_view_keyexpr_from_str_unchecked(&ke, server_query);
	z_liveliness_subscriber_options_default(&watch_opts);
	watch_opts.history = true; /* すでにいる Server も知らせてもらう */
	if (z_liveliness_declare_subscriber(z_loan(g.session), &c->server_watch, z_loan(ke),
					    z_move(closure), &watch_opts) < 0) {
		LOG_ERR("unable to watch service servers");
		z_drop(z_move(c->token));
		return NULL;
	}

	rmw_zenoh_fill_gid(c->gid, z_loan(g.session), (uint32_t)id);
	c->used = true;
	g.next_entity_id++;

	LOG_INF("client: %s", c->keyexpr);
	return c;
}

int mros_z_client_call_raw(mros_z_client_t *client, int64_t seq, const uint8_t *cdr, size_t len,
			   uint32_t timeout_ms)
{
	if (!g.opened || client == NULL || !client->used || cdr == NULL || len < 4) {
		return -EINVAL;
	}

	z_owned_bytes_t payload;
	z_owned_bytes_t attachment;
	z_owned_encoding_t encoding;
	int ret;

	if (z_bytes_copy_from_buf(&payload, cdr, len) < 0) {
		return -ENOMEM;
	}
	ret = rmw_zenoh_build_attachment(&attachment, seq, rmw_zenoh_now_ns(), client->gid);
	if (ret < 0) {
		z_drop(z_move(payload));
		return ret;
	}
	ret = rmw_zenoh_make_cdr_encoding(&encoding);
	if (ret < 0) {
		z_drop(z_move(payload));
		z_drop(z_move(attachment));
		return ret;
	}

	struct mros_z_call *call = NULL;

	k_mutex_lock(&request_lock, K_FOREVER);
	for (int i = 0; i < CONFIG_MROS_Z_MAX_PENDING_CALLS; i++) {
		if (!g.calls[i].used) {
			call = &g.calls[i];
			call->used = true;
			call->replied = false;
			call->client = client;
			call->seq = seq;
			break;
		}
	}
	k_mutex_unlock(&request_lock);
	if (call == NULL) {
		z_drop(z_move(payload));
		z_drop(z_move(attachment));
		z_drop(z_move(encoding));
		return -EBUSY;
	}

	z_owned_closure_reply_t closure;
	z_view_keyexpr_t ke;
	z_get_options_t opts;

	z_closure(&closure, on_reply, on_call_done, call);
	z_view_keyexpr_from_str_unchecked(&ke, client->keyexpr);
	z_get_options_default(&opts);
	opts.payload = z_move(payload);
	opts.encoding = z_move(encoding);
	opts.attachment = z_move(attachment);
	opts.target = Z_QUERY_TARGET_ALL_COMPLETE; /* rmw_zenoh のクライアントと同じ */
	opts.consolidation = z_query_consolidation_none();
	opts.timeout_ms = timeout_ms;

	/* 失敗しても on_call_done が呼ばれるので、結果は cb で知らせる */
	if (z_get(z_loan(g.session), z_loan(ke), "", z_move(closure), &opts) < 0) {
		LOG_ERR("unable to send the request");
	}
	return 0;
}

/*
 * 問い合わせは送らず、通知で覚えている状態を見る。
 * （呼ぶたびに z_liveliness_get を送ると、Server がいるときに zenoh-pico のヒープが増え続けた）
 */
int mros_z_client_server_is_ready(mros_z_client_t *client, uint32_t wait_ms)
{
	if (!g.opened || client == NULL || !client->used) {
		return -EINVAL;
	}

	k_sem_reset(&client->server_sem);
	if (server_known(client)) {
		return 1;
	}
	(void)k_sem_take(&client->server_sem, K_MSEC(wait_ms));
	return server_known(client) ? 1 : 0;
}
