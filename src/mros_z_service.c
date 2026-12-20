/* mros-z の Service Server（CONFIG_MROS_Z_SERVICE、#11） */
#include <errno.h>
#include <stdbool.h>
#include <string.h>

#include <zenoh-pico.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "mros_z_internal.h"
#include "rmw_zenoh_compat.h"

LOG_MODULE_DECLARE(mros_z, CONFIG_MROS_Z_LOG_LEVEL);

struct mros_z_service {
	bool used;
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

static struct mros_z_service services[CONFIG_MROS_Z_MAX_SERVICES];
static struct mros_z_request requests[CONFIG_MROS_Z_MAX_PENDING_REQUESTS];

static void services_fini(void)
{
	for (int i = 0; i < CONFIG_MROS_Z_MAX_SERVICES; i++) {
		if (services[i].used) {
			z_drop(z_move(services[i].queryable));
			z_drop(z_move(services[i].token));
		}
	}
	for (int i = 0; i < CONFIG_MROS_Z_MAX_PENDING_REQUESTS; i++) {
		if (requests[i].used) {
			z_drop(z_move(requests[i].query));
		}
	}
	memset(services, 0, sizeof(services));
	memset(requests, 0, sizeof(requests));
}

static struct mros_z_request *request_alloc(void)
{
	struct mros_z_request *r = NULL;

	k_mutex_lock(&mros_z_slot_lock, K_FOREVER);
	for (int i = 0; i < CONFIG_MROS_Z_MAX_PENDING_REQUESTS; i++) {
		if (!requests[i].used) {
			r = &requests[i];
			r->used = true;
			break;
		}
	}
	k_mutex_unlock(&mros_z_slot_lock);
	return r;
}

/* query を解放して、スロットを空ける（query を drop すると、クライアントには応答の終わりが伝わる） */
void mros_z_request_release(mros_z_request_t *request)
{
	if (request == NULL) {
		return;
	}
	z_drop(z_move(request->query));

	k_mutex_lock(&mros_z_slot_lock, K_FOREVER);
	request->used = false;
	k_mutex_unlock(&mros_z_slot_lock);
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
		k_mutex_lock(&mros_z_slot_lock, K_FOREVER);
		req->used = false;
		k_mutex_unlock(&mros_z_slot_lock);
		return;
	}
	if (z_query_clone(&req->query, query) < 0) {
		LOG_ERR("unable to keep the query; dropped");
		k_mutex_lock(&mros_z_slot_lock, K_FOREVER);
		req->used = false;
		k_mutex_unlock(&mros_z_slot_lock);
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
	if (!mros_z_core.opened || service == NULL || type_name == NULL || type_hash == NULL || cb == NULL) {
		return NULL;
	}

	struct mros_z_service *s = NULL;

	for (int i = 0; i < CONFIG_MROS_Z_MAX_SERVICES; i++) {
		if (!services[i].used) {
			s = &services[i];
			break;
		}
	}
	if (s == NULL) {
		LOG_ERR("too many services (CONFIG_MROS_Z_MAX_SERVICES)");
		return NULL;
	}

	int id = mros_z_core.next_entity_id;
	/* zenoh-pico は、declare のときに key expression を複製するので、ここで持つ必要はない */
	char keyexpr[MROS_Z_KEYEXPR_LEN];
	char lv[MROS_Z_LIVELINESS_LEN];

	if (mros_z_build_data_keyexpr(keyexpr, sizeof(keyexpr), service, type_name, type_hash) < 0 ||
	    rmw_zenoh_build_service_liveliness(lv, sizeof(lv), mros_z_core.zid, MROS_Z_NODE_ID, id,
					       CONFIG_MROS_Z_NODE_NAME, service, type_name,
					       type_hash) < 0) {
		LOG_ERR("service name too long: %s", service);
		return NULL;
	}

	int zret;
	int attempt = 0;

	do {
		zret = rmw_zenoh_declare_liveliness_token(z_loan(mros_z_core.session), lv, &s->token);
	} while (mros_z_should_retry(zret, attempt++, "service token"));
	if (zret < 0) {
		LOG_ERR("unable to declare service liveliness token (zenoh err %d)", zret);
		return NULL;
	}

	s->cb = cb;
	s->user_data = user_data;

	z_owned_closure_query_t closure;
	z_view_keyexpr_t ke;
	z_queryable_options_t opts;

	z_view_keyexpr_from_str_unchecked(&ke, keyexpr);
	z_queryable_options_default(&opts);
	opts.complete = true; /* rmw_zenoh のクライアントは ALL_COMPLETE で問い合わせる */
	attempt = 0;
	do {
		/* 失敗しても closure は使われてしまうので、毎回作る */
		z_closure(&closure, on_query, NULL, s);
		zret = z_declare_queryable(z_loan(mros_z_core.session), &s->queryable, z_loan(ke),
					   z_move(closure), &opts);
	} while (mros_z_should_retry(zret, attempt++, "queryable"));
	if (zret < 0) {
		LOG_ERR("unable to declare queryable (zenoh err %d)", zret);
		z_drop(z_move(s->token));
		return NULL;
	}

	s->used = true;
	mros_z_core.next_entity_id++;
	mros_z_register_fini(services_fini);

	LOG_INF("service: %s", keyexpr);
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
