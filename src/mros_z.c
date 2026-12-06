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
/* net_if.h は dhcpv4.h より先に include する（逆だと struct net_if の型が合わない） */
#include <zephyr/net/net_if.h>
#include <zephyr/net/dhcpv4.h>
#include <zephyr/net/net_mgmt.h>
#endif

#include <mros_z/mros_z.h>

#include "rmw_zenoh_compat.h"

LOG_MODULE_REGISTER(mros_z, CONFIG_MROS_Z_LOG_LEVEL);

#define NODE_ID 0
#define KEYEXPR_LEN 192
#define LIVELINESS_LEN 512
#define STRING_BUF_LEN 256

struct mros_z_publisher {
	bool used;
	char keyexpr[KEYEXPR_LEN];
	z_owned_liveliness_token_t token;
	z_owned_publisher_t pub;
	uint8_t gid[16];
	int64_t seq;
};

struct mros_z_subscription {
	bool used;
	char keyexpr[KEYEXPR_LEN];
	z_owned_liveliness_token_t token;
	z_owned_subscriber_t sub;
	mros_z_string_cb_t cb;
	mros_z_raw_cb_t raw_cb;
	void *user_data;
};

static struct {
	bool opened;
	z_owned_session_t session;
	z_owned_liveliness_token_t node_token;
	char zid[64];
	int next_entity_id; /* NODE_ID (0) とは別に 1 から振る */
	struct mros_z_publisher pubs[CONFIG_MROS_Z_MAX_PUBLISHERS];
	struct mros_z_subscription subs[CONFIG_MROS_Z_MAX_SUBSCRIPTIONS];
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

#if defined(CONFIG_MROS_Z_WAIT_NETWORK)
static K_SEM_DEFINE(net_ready, 0, 1);
static struct net_mgmt_event_callback net_cb;

static void net_ipv4_handler(struct net_mgmt_event_callback *cb, uint64_t mgmt_event,
			     struct net_if *iface)
{
	ARG_UNUSED(cb);
	ARG_UNUSED(iface);

	if (mgmt_event == NET_EVENT_IPV4_ADDR_ADD) {
		k_sem_give(&net_ready);
	}
}

/* IPv4 アドレスが付くまで待つ。すでに付いていれば、すぐ戻る */
static int wait_ipv4(void)
{
	struct net_if *iface = net_if_get_default();
	int ret = 0;

	if (iface == NULL) {
		LOG_ERR("no network interface");
		return -ENODEV;
	}

	/* 先にコールバックを登録してから確認する（確認と登録の間に付いても取りこぼさない） */
	net_mgmt_init_event_callback(&net_cb, net_ipv4_handler, NET_EVENT_IPV4_ADDR_ADD);
	net_mgmt_add_event_callback(&net_cb);

	if (net_if_ipv4_get_global_addr(iface, NET_ADDR_PREFERRED) == NULL) {
		LOG_INF("waiting for an IPv4 address (DHCPv4)...");
		net_dhcpv4_start(iface);
		if (k_sem_take(&net_ready, K_SECONDS(CONFIG_MROS_Z_NETWORK_TIMEOUT_SEC)) != 0) {
			LOG_ERR("DHCPv4 timeout");
			ret = -ETIMEDOUT;
		}
	}

	net_mgmt_del_event_callback(&net_cb);
	return ret;
}
#endif /* CONFIG_MROS_Z_WAIT_NETWORK */

int mros_z_init(const char *locator)
{
	if (g.opened) {
		return -EALREADY;
	}
#if defined(CONFIG_MROS_Z_WAIT_NETWORK)
	int net_ret = wait_ipv4();

	if (net_ret != 0) {
		return net_ret;
	}
#endif
	if (locator == NULL) {
		locator = CONFIG_MROS_Z_LOCATOR;
	}

	z_owned_config_t config;

	z_config_default(&config);
	zp_config_insert(z_loan_mut(config), Z_CONFIG_MODE_KEY, "client");
	if (locator[0] != '\0') {
		LOG_INF("locator: %s", locator);
		zp_config_insert(z_loan_mut(config), Z_CONFIG_CONNECT_KEY, locator);
	}

	LOG_INF("opening zenoh session...");
	if (z_open(&g.session, z_move(config), NULL) < 0) {
		LOG_ERR("unable to open session");
		return -EIO;
	}

	zp_start_read_task(z_loan_mut(g.session), NULL);
	zp_start_lease_task(z_loan_mut(g.session), NULL);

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

void mros_z_fini(void)
{
	if (!g.opened) {
		return;
	}

	for (int i = 0; i < CONFIG_MROS_Z_MAX_PUBLISHERS; i++) {
		if (g.pubs[i].used) {
			z_drop(z_move(g.pubs[i].pub));
			z_drop(z_move(g.pubs[i].token));
		}
	}
	for (int i = 0; i < CONFIG_MROS_Z_MAX_SUBSCRIPTIONS; i++) {
		if (g.subs[i].used) {
			z_drop(z_move(g.subs[i].sub));
			z_drop(z_move(g.subs[i].token));
		}
	}
	z_drop(z_move(g.node_token));
	z_drop(z_move(g.session));

	memset(&g, 0, sizeof(g));
}

static mros_z_publisher_t *create_publisher(const char *topic, const char *type_name,
					   const char *type_hash)
{
	if (!g.opened || topic == NULL) {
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
					   type_name, type_hash) < 0) {
		LOG_ERR("topic name too long: %s", topic);
		return NULL;
	}

	if (rmw_zenoh_declare_liveliness_token(z_loan(g.session), lv, &p->token) < 0) {
		LOG_ERR("unable to declare publisher liveliness token");
		return NULL;
	}

	z_view_keyexpr_t ke;

	z_view_keyexpr_from_str_unchecked(&ke, p->keyexpr);
	if (z_declare_publisher(z_loan(g.session), &p->pub, z_loan(ke), NULL) < 0) {
		LOG_ERR("unable to declare publisher");
		z_drop(z_move(p->token));
		return NULL;
	}

	rmw_zenoh_fill_gid(p->gid, z_loan(g.session), (uint32_t)id);
	p->seq = 0;
	p->used = true;
	g.next_entity_id++;

	LOG_INF("publisher: %s", p->keyexpr);
	return p;
}

static int publish_payload(mros_z_publisher_t *pub, z_owned_bytes_t *payload)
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

	if (z_publisher_put(z_loan(pub->pub), z_move(*payload), &opts) < 0) {
		return -EIO;
	}
	pub->seq++;
	return 0;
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
						  mros_z_raw_cb_t raw_cb, void *user_data)
{
	if (!g.opened || topic == NULL || (cb == NULL && raw_cb == NULL)) {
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
					   type_name, type_hash) < 0) {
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
	if (z_declare_subscriber(z_loan(g.session), &s->sub, z_loan(ke), z_move(closure),
				 NULL) < 0) {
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
	return create_publisher(topic, RMW_ZENOH_STRING_TYPE_NAME, RMW_ZENOH_STRING_TYPE_HASH);
}

mros_z_publisher_t *mros_z_create_publisher_raw(const char *topic, const char *type_name,
						const char *type_hash)
{
	if (type_name == NULL || type_hash == NULL) {
		return NULL;
	}
	return create_publisher(topic, type_name, type_hash);
}

mros_z_subscription_t *mros_z_create_subscription_string(const char *topic,
							 mros_z_string_cb_t cb,
							 void *user_data)
{
	return create_subscription(topic, RMW_ZENOH_STRING_TYPE_NAME,
				   RMW_ZENOH_STRING_TYPE_HASH, cb, NULL, user_data);
}

mros_z_subscription_t *mros_z_create_subscription_raw(const char *topic, const char *type_name,
						      const char *type_hash, mros_z_raw_cb_t cb,
						      void *user_data)
{
	if (type_name == NULL || type_hash == NULL) {
		return NULL;
	}
	return create_subscription(topic, type_name, type_hash, NULL, cb, user_data);
}
