/* mros-z の Service Client（CONFIG_MROS_Z_CLIENT） */
#include <errno.h>
#include <stdbool.h>
#include <string.h>

#include <zenoh-pico.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "mros_z_internal.h"
#include "rmw_zenoh_compat.h"

LOG_MODULE_DECLARE(mros_z, CONFIG_MROS_Z_LOG_LEVEL);

/* 同じ名前の Service Server を、同時に覚える数 */
#define MAX_WATCHED_SERVERS 4

struct mros_z_client {
	bool used;
	char keyexpr[MROS_Z_KEYEXPR_LEN];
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

static struct mros_z_client clients[CONFIG_MROS_Z_MAX_CLIENTS];
static struct mros_z_call calls[CONFIG_MROS_Z_MAX_PENDING_CALLS];

static void clients_fini(void)
{
	for (int i = 0; i < CONFIG_MROS_Z_MAX_CLIENTS; i++) {
		if (clients[i].used) {
			z_drop(z_move(clients[i].server_watch));
			z_drop(z_move(clients[i].token));
		}
	}
	memset(clients, 0, sizeof(clients));
	memset(calls, 0, sizeof(calls));
}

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
	k_mutex_lock(&mros_z_slot_lock, K_FOREVER);
	call->used = false;
	k_mutex_unlock(&mros_z_slot_lock);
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

	k_mutex_lock(&mros_z_slot_lock, K_FOREVER);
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
	k_mutex_unlock(&mros_z_slot_lock);

	if (alive) {
		k_sem_give(&c->server_sem);
	}
}

static bool server_known(struct mros_z_client *c)
{
	bool known = false;

	k_mutex_lock(&mros_z_slot_lock, K_FOREVER);
	for (int i = 0; i < MAX_WATCHED_SERVERS; i++) {
		known = known || c->servers[i] != 0;
	}
	k_mutex_unlock(&mros_z_slot_lock);
	return known;
}

mros_z_client_t *mros_z_create_client_raw(const char *service, const char *type_name,
					  const char *type_hash, mros_z_response_cb_t cb,
					  void *user_data)
{
	if (!mros_z_core.opened || service == NULL || type_name == NULL || type_hash == NULL || cb == NULL) {
		return NULL;
	}

	struct mros_z_client *c = NULL;

	for (int i = 0; i < CONFIG_MROS_Z_MAX_CLIENTS; i++) {
		if (!clients[i].used) {
			c = &clients[i];
			break;
		}
	}
	if (c == NULL) {
		LOG_ERR("too many clients (CONFIG_MROS_Z_MAX_CLIENTS)");
		return NULL;
	}

	int id = mros_z_core.next_entity_id;
	char lv[MROS_Z_LIVELINESS_LEN];
	char server_query[MROS_Z_LIVELINESS_LEN];

	if (mros_z_build_data_keyexpr(c->keyexpr, sizeof(c->keyexpr), service, type_name, type_hash) < 0 ||
	    rmw_zenoh_build_client_liveliness(lv, sizeof(lv), mros_z_core.zid, MROS_Z_NODE_ID, id,
					      CONFIG_MROS_Z_NODE_NAME, service, type_name,
					      type_hash) < 0 ||
	    rmw_zenoh_build_service_server_query(server_query, sizeof(server_query), service,
						 type_name, type_hash) < 0) {
		LOG_ERR("service name too long: %s", service);
		return NULL;
	}

	int zret;
	int attempt = 0;

	do {
		zret = rmw_zenoh_declare_liveliness_token(z_loan(mros_z_core.session), lv, &c->token);
	} while (mros_z_should_retry(zret, attempt++, "client token"));
	if (zret < 0) {
		LOG_ERR("unable to declare client liveliness token (zenoh err %d)", zret);
		return NULL;
	}

	c->cb = cb;
	c->user_data = user_data;
	k_sem_init(&c->server_sem, 0, 1);
	memset(c->servers, 0, sizeof(c->servers));

	z_owned_closure_sample_t closure;
	z_view_keyexpr_t ke;
	z_liveliness_subscriber_options_t watch_opts;

	z_view_keyexpr_from_str_unchecked(&ke, server_query);
	z_liveliness_subscriber_options_default(&watch_opts);
	watch_opts.history = true; /* すでにいる Server も知らせてもらう */
	attempt = 0;
	do {
		/* 失敗しても closure は使われてしまうので、毎回作る */
		z_closure(&closure, on_server_liveliness, NULL, c);
		zret = z_liveliness_declare_subscriber(z_loan(mros_z_core.session),
						       &c->server_watch, z_loan(ke),
						       z_move(closure), &watch_opts);
	} while (mros_z_should_retry(zret, attempt++, "server watch"));
	if (zret < 0) {
		LOG_ERR("unable to watch service servers (zenoh err %d)", zret);
		z_drop(z_move(c->token));
		return NULL;
	}

	rmw_zenoh_fill_gid(c->gid, z_loan(mros_z_core.session), (uint32_t)id);
	c->used = true;
	mros_z_core.next_entity_id++;
	mros_z_register_fini(clients_fini);

	LOG_INF("client: %s", c->keyexpr);
	return c;
}

int mros_z_client_call_raw(mros_z_client_t *client, int64_t seq, const uint8_t *cdr, size_t len,
			   uint32_t timeout_ms)
{
	if (!mros_z_core.opened || client == NULL || !client->used || cdr == NULL || len < 4) {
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

	k_mutex_lock(&mros_z_slot_lock, K_FOREVER);
	for (int i = 0; i < CONFIG_MROS_Z_MAX_PENDING_CALLS; i++) {
		if (!calls[i].used) {
			call = &calls[i];
			call->used = true;
			call->replied = false;
			call->client = client;
			call->seq = seq;
			break;
		}
	}
	k_mutex_unlock(&mros_z_slot_lock);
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
	if (z_get(z_loan(mros_z_core.session), z_loan(ke), "", z_move(closure), &opts) < 0) {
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
	if (!mros_z_core.opened || client == NULL || !client->used) {
		return -EINVAL;
	}

	k_sem_reset(&client->server_sem);
	if (server_known(client)) {
		return 1;
	}
	(void)k_sem_take(&client->server_sem, K_MSEC(wait_ms));
	return server_known(client) ? 1 : 0;
}
