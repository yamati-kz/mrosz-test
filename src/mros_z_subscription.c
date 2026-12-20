/* mros-z の Subscription（CONFIG_MROS_Z_SUBSCRIPTION） */
#include <errno.h>
#include <stdbool.h>
#include <string.h>

#include <zenoh-pico.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "mros_z_internal.h"
#include "rmw_zenoh_compat.h"

LOG_MODULE_DECLARE(mros_z, CONFIG_MROS_Z_LOG_LEVEL);

struct mros_z_subscription {
	bool used;
	z_owned_liveliness_token_t token;
	z_owned_subscriber_t sub;
#if defined(CONFIG_MROS_Z_TRANSIENT_LOCAL)
	bool advanced; /* true なら adv_sub を使う（transient_local） */
	ze_owned_advanced_subscriber_t adv_sub;
#endif
	void *cb; /* raw なら mros_z_raw_cb_t、String なら mros_z_string_cb_t（mros_z_string.c） */
	void *user_data;
};

static struct mros_z_subscription subs[CONFIG_MROS_Z_MAX_SUBSCRIPTIONS];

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

static void subscriptions_fini(void)
{
	for (int i = 0; i < CONFIG_MROS_Z_MAX_SUBSCRIPTIONS; i++) {
		if (subs[i].used) {
			undeclare_subscription(&subs[i]);
			z_drop(z_move(subs[i].token));
		}
	}
	memset(subs, 0, sizeof(subs));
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
		return ze_declare_advanced_subscriber(z_loan(mros_z_core.session), &s->adv_sub, ke,
						      z_move(*closure), &opts);
	}
#else
	ARG_UNUSED(qos);
#endif
	return z_declare_subscriber(z_loan(mros_z_core.session), &s->sub, ke, z_move(*closure),
				    NULL);
}

mros_z_subscription_t *mros_z_create_subscription_closure(const char *topic, const char *type_name,
							  const char *type_hash,
							  const mros_z_qos_t *qos,
							  void (*handler)(z_loaned_sample_t *,
									  void *),
							  void *cb, void *user_data)
{
	struct mros_z_core *g = &mros_z_core;

	if (!g->opened || topic == NULL || type_name == NULL || type_hash == NULL ||
	    qos == NULL || cb == NULL || !mros_z_qos_is_supported(qos, topic)) {
		return NULL;
	}

	struct mros_z_subscription *s = NULL;

	for (int i = 0; i < CONFIG_MROS_Z_MAX_SUBSCRIPTIONS; i++) {
		if (!subs[i].used) {
			s = &subs[i];
			break;
		}
	}
	if (s == NULL) {
		LOG_ERR("too many subscriptions (CONFIG_MROS_Z_MAX_SUBSCRIPTIONS)");
		return NULL;
	}

	int id = g->next_entity_id;
	/* zenoh-pico は、declare のときに key expression を複製するので、ここで持つ必要はない */
	char keyexpr[MROS_Z_KEYEXPR_LEN];
	char lv[MROS_Z_LIVELINESS_LEN];

	if (mros_z_build_data_keyexpr(keyexpr, sizeof(keyexpr), topic, type_name,
				      type_hash) < 0 ||
	    rmw_zenoh_build_sub_liveliness(lv, sizeof(lv), g->zid, MROS_Z_NODE_ID, id,
					   CONFIG_MROS_Z_NODE_NAME, topic, type_name, type_hash,
					   qos) < 0) {
		LOG_ERR("topic name too long: %s", topic);
		return NULL;
	}

	int zret;
	int attempt = 0;

	do {
		zret = rmw_zenoh_declare_liveliness_token(z_loan(g->session), lv, &s->token);
	} while (mros_z_should_retry(zret, attempt++, "subscription token"));
	if (zret < 0) {
		LOG_ERR("unable to declare subscription liveliness token (zenoh err %d)", zret);
		return NULL;
	}

	s->cb = cb;
	s->user_data = user_data;

	z_owned_closure_sample_t closure;
	z_view_keyexpr_t ke;

	z_view_keyexpr_from_str_unchecked(&ke, keyexpr);
	attempt = 0;
	do {
		/* 失敗しても closure は使われてしまうので、毎回作る */
		z_closure(&closure, handler, NULL, s);
		zret = declare_subscription(s, z_loan(ke), &closure, qos);
	} while (mros_z_should_retry(zret, attempt++, "subscriber"));
	if (zret < 0) {
		LOG_ERR("unable to declare subscriber (zenoh err %d)", zret);
		z_drop(z_move(s->token));
		return NULL;
	}

	s->used = true;
	g->next_entity_id++;
	mros_z_register_fini(subscriptions_fini);

	LOG_INF("subscription: %s", keyexpr);
	return s;
}

void *mros_z_subscription_cb(const mros_z_subscription_t *sub)
{
	return sub->cb;
}

void *mros_z_subscription_user_data(const mros_z_subscription_t *sub)
{
	return sub->user_data;
}

/* zenoh の受信スレッドから呼ばれる */
static void on_raw_sample(z_loaned_sample_t *sample, void *arg)
{
	struct mros_z_subscription *s = arg;
	z_owned_slice_t slice;

	if (z_bytes_to_slice(z_sample_payload(sample), &slice) < 0) {
		LOG_ERR("unable to read the payload");
		return;
	}
	((mros_z_raw_cb_t)s->cb)(z_slice_data(z_loan(slice)), z_slice_len(z_loan(slice)),
				 s->user_data);
	z_drop(z_move(slice));
}

mros_z_subscription_t *mros_z_create_subscription_qos(const char *topic, const char *type_name,
						      const char *type_hash,
						      const mros_z_qos_t *qos, mros_z_raw_cb_t cb,
						      void *user_data)
{
	return mros_z_create_subscription_closure(topic, type_name, type_hash, qos, on_raw_sample,
						  (void *)cb, user_data);
}

mros_z_subscription_t *mros_z_create_subscription_raw(const char *topic, const char *type_name,
						      const char *type_hash, mros_z_raw_cb_t cb,
						      void *user_data)
{
	return mros_z_create_subscription_qos(topic, type_name, type_hash,
					      &mros_z_default_sub_qos, cb, user_data);
}
