/* mros-z の Publisher（CONFIG_MROS_Z_PUBLISHER） */
#include <errno.h>
#include <stdbool.h>
#include <string.h>

#include <zenoh-pico.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/printk.h>

#include "mros_z_internal.h"
#include "rmw_zenoh_compat.h"

LOG_MODULE_DECLARE(mros_z, CONFIG_MROS_Z_LOG_LEVEL);

struct mros_z_publisher {
	bool used;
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

static struct mros_z_publisher pubs[CONFIG_MROS_Z_MAX_PUBLISHERS];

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

static void publishers_fini(void)
{
	for (int i = 0; i < CONFIG_MROS_Z_MAX_PUBLISHERS; i++) {
		if (pubs[i].used) {
			undeclare_publisher(&pubs[i]);
			z_drop(z_move(pubs[i].token));
		}
	}
	memset(pubs, 0, sizeof(pubs));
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
		return ze_declare_advanced_publisher(z_loan(mros_z_core.session), &p->adv_pub, ke,
						     &opts);
	}
#else
	ARG_UNUSED(qos);
#endif
	return z_declare_publisher(z_loan(mros_z_core.session), &p->pub, ke, pub_opts);
}

static mros_z_publisher_t *create_publisher(const char *topic, const char *type_name,
					    const char *type_hash, const mros_z_qos_t *qos)
{
	struct mros_z_core *g = &mros_z_core;

	if (!g->opened || topic == NULL || !mros_z_qos_is_supported(qos, topic)) {
		return NULL;
	}

	struct mros_z_publisher *p = NULL;

	for (int i = 0; i < CONFIG_MROS_Z_MAX_PUBLISHERS; i++) {
		if (!pubs[i].used) {
			p = &pubs[i];
			break;
		}
	}
	if (p == NULL) {
		LOG_ERR("too many publishers (CONFIG_MROS_Z_MAX_PUBLISHERS)");
		return NULL;
	}

	int id = g->next_entity_id;
	/* zenoh-pico は、declare のときに key expression を複製するので、ここで持つ必要はない */
	char keyexpr[MROS_Z_KEYEXPR_LEN];
	char lv[MROS_Z_LIVELINESS_LEN];

	if (mros_z_build_data_keyexpr(keyexpr, sizeof(keyexpr), topic, type_name,
				      type_hash) < 0 ||
	    rmw_zenoh_build_pub_liveliness(lv, sizeof(lv), g->zid, MROS_Z_NODE_ID, id,
					   CONFIG_MROS_Z_NODE_NAME, topic, type_name, type_hash,
					   qos) < 0) {
		LOG_ERR("topic name too long: %s", topic);
		return NULL;
	}

	int zret;
	int attempt = 0;

	do {
		zret = rmw_zenoh_declare_liveliness_token(z_loan(g->session), lv, &p->token);
	} while (mros_z_should_retry(zret, attempt++, "publisher token"));
	if (zret < 0) {
		LOG_ERR("unable to declare publisher liveliness token (zenoh err %d)", zret);
		return NULL;
	}

	z_view_keyexpr_t ke;

	z_view_keyexpr_from_str_unchecked(&ke, keyexpr);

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
	attempt = 0;
	do {
		zret = declare_publisher(p, z_loan(ke), &pub_opts, qos);
	} while (mros_z_should_retry(zret, attempt++, "publisher"));
	if (zret < 0) {
		LOG_ERR("unable to declare publisher (zenoh err %d)", zret);
		z_drop(z_move(p->token));
		return NULL;
	}

	rmw_zenoh_fill_gid(p->gid, z_loan(g->session), (uint32_t)id);
	p->seq = 0;
	k_mutex_init(&p->lock);
	p->used = true;
	g->next_entity_id++;
	mros_z_register_fini(publishers_fini);

	LOG_INF("publisher: %s", keyexpr);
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

int mros_z_publish_payload(mros_z_publisher_t *pub, z_owned_bytes_t *payload)
{
	k_mutex_lock(&pub->lock, K_FOREVER);
	int ret = publish_payload_locked(pub, payload);

	k_mutex_unlock(&pub->lock);
	return ret;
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
	return mros_z_publish_payload(pub, &payload);
}

mros_z_publisher_t *mros_z_create_publisher_qos(const char *topic, const char *type_name,
						const char *type_hash, const mros_z_qos_t *qos)
{
	if (type_name == NULL || type_hash == NULL || qos == NULL) {
		return NULL;
	}
	return create_publisher(topic, type_name, type_hash, qos);
}

mros_z_publisher_t *mros_z_create_publisher_raw(const char *topic, const char *type_name,
						const char *type_hash)
{
	return mros_z_create_publisher_qos(topic, type_name, type_hash, &mros_z_default_pub_qos);
}

bool mros_z_publisher_is_used(const mros_z_publisher_t *pub)
{
	return pub != NULL && pub->used;
}
