/*
 * mros-z のセッションとノード（どの機能を使うときも必ずリンクされる部分）
 *
 * 呼び出しの流れ:
 *   z_open -> read/lease タスク開始 -> ノードの liveliness token
 *   -> (Publisher / Subscription / Service / Client ごとに) liveliness token + declare
 * Publisher などは、機能ごとのファイル（mros_z_internal.h を参照）にある。
 *
 * 注意:
 *  - スレッドセーフではない。init / create_* は 1 つのスレッドから順に呼ぶこと
 *  - Publisher などの個数は Kconfig の上限まで（malloc は使わない）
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

#include "mros_z_internal.h"
#include "rmw_zenoh_compat.h"
#if defined(CONFIG_MROS_Z_SCOUTING_ANSWER)
#include "mros_z_scout.h"
#endif

LOG_MODULE_REGISTER(mros_z, CONFIG_MROS_Z_LOG_LEVEL);

/* 登録できる終了処理の数（Publisher、Subscription、Service、Client） */
#define MAX_FINI 4

struct mros_z_core mros_z_core;
K_MUTEX_DEFINE(mros_z_slot_lock);

static mros_z_fini_fn fini_fns[MAX_FINI];

const mros_z_qos_t mros_z_default_pub_qos = {MROS_Z_RELIABLE, MROS_Z_VOLATILE, MROS_Z_KEEP_LAST,
					     7};
const mros_z_qos_t mros_z_default_sub_qos = {MROS_Z_RELIABLE, MROS_Z_VOLATILE, MROS_Z_KEEP_LAST,
					     10};

int mros_z_build_data_keyexpr(char *buf, size_t len, const char *topic, const char *type_name,
			      const char *type_hash)
{
	if (topic[0] == '/') {
		topic++;
	}
	int ret = snprintk(buf, len, "%d/%s/%s/%s", RMW_ZENOH_DOMAIN_ID, topic, type_name,
			   type_hash);

	return (ret < 0 || (size_t)ret >= len) ? -ENOMEM : 0;
}

void mros_z_register_fini(mros_z_fini_fn fn)
{
	for (int i = 0; i < MAX_FINI; i++) {
		if (fini_fns[i] == fn) {
			return;
		}
		if (fini_fns[i] == NULL) {
			fini_fns[i] = fn;
			return;
		}
	}
}

bool mros_z_should_retry(int zret, int attempt, const char *what)
{
	if (zret != _Z_ERR_TRANSPORT_TX_FAILED || attempt >= MROS_Z_TX_RETRIES) {
		return false;
	}
	LOG_WRN("%s: send failed (zenoh err %d), retry %d/%d", what, zret, attempt + 1,
		MROS_Z_TX_RETRIES);
	k_msleep(50 * (attempt + 1));
	return true;
}

bool mros_z_qos_is_supported(const mros_z_qos_t *qos, const char *topic)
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

int mros_z_init(const char *locator)
{
	struct mros_z_core *g = &mros_z_core;

	if (g->opened) {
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
#elif defined(CONFIG_MROS_Z_SCOUTING)
	/* locator が空の client は、マルチキャストの scouting でルータか peer を探す */
	const bool scouting = (locator[0] == '\0');
#else
	const bool scouting = false;

	if (locator[0] == '\0') {
		LOG_ERR("empty locator needs CONFIG_MROS_Z_SCOUTING=y");
		return -EINVAL;
	}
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
		}
#if defined(CONFIG_MROS_Z_SCOUTING) && !defined(CONFIG_MROS_Z_MODE_PEER)
		else if (scouting) {
			zp_config_insert(z_loan_mut(config), Z_CONFIG_SCOUTING_TIMEOUT_KEY,
					 STRINGIFY(CONFIG_MROS_Z_SCOUTING_TIMEOUT_MS));
			zp_config_insert(z_loan_mut(config), Z_CONFIG_SCOUTING_WHAT_KEY,
					 STRINGIFY(CONFIG_MROS_Z_SCOUTING_WHAT));
			if (rounds == 0) {
				LOG_INF("no locator: scouting (what %d, %d ms)", CONFIG_MROS_Z_SCOUTING_WHAT,
					CONFIG_MROS_Z_SCOUTING_TIMEOUT_MS);
			}
		}
#endif

		if (rounds == 0) {
			LOG_INF("opening zenoh session...");
		}
		zret = z_open(&g->session, z_move(config), NULL);
		rounds++;
		/* scouting は 1 回で終わり、CONNECT_TIMEOUT が効かないので、ここで繰り返す */
	} while (scouting && zret == _Z_ERR_SCOUT_NO_RESULTS && CONFIG_MROS_Z_CONNECT_TIMEOUT_MS != 0 &&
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
	_Z_RC_IN_VAL(z_loan(g->session))->_entity_id = (z_random_u32() & 0x3fffffffU) | 0x10000U;
	LOG_INF("first entity id: %u", _Z_RC_IN_VAL(z_loan(g->session))->_entity_id);
#endif

	zp_start_read_task(z_loan_mut(g->session), NULL);
	zp_start_lease_task(z_loan_mut(g->session), NULL);
#if defined(CONFIG_MROS_Z_SCOUTING_ANSWER)
	mros_z_scout_answer_start(z_loan(g->session));
#endif

	int ret = rmw_zenoh_zid_to_str(z_loan(g->session), g->zid, sizeof(g->zid));

	if (ret < 0) {
		LOG_ERR("unable to stringify session zid");
		goto fail;
	}
	LOG_INF("session zid: %s", g->zid);

	char node_lv[MROS_Z_LIVELINESS_LEN];

	ret = rmw_zenoh_build_node_liveliness(node_lv, sizeof(node_lv), g->zid, MROS_Z_NODE_ID,
					      CONFIG_MROS_Z_NODE_NAME);
	if (ret < 0) {
		LOG_ERR("unable to build node liveliness keyexpr");
		goto fail;
	}
	int attempt = 0;

	do {
		ret = rmw_zenoh_declare_liveliness_token(z_loan(g->session), node_lv, &g->node_token);
	} while (mros_z_should_retry(ret, attempt++, "node token"));
	if (ret < 0) {
		LOG_ERR("unable to declare node liveliness token (zenoh err %d)", ret);
		ret = -EIO;
		goto fail;
	}
	LOG_INF("node token: %s", node_lv);

	g->next_entity_id = 1;
	g->opened = true;
	return 0;

fail:
	z_drop(z_move(g->session));
	return ret;
}

void mros_z_fini(void)
{
	struct mros_z_core *g = &mros_z_core;

	if (!g->opened) {
		return;
	}

	/* 機能ごとの終了処理（登録した順。それぞれ、自分の entity の宣言を取り消して、状態を消す） */
	for (int i = 0; i < MAX_FINI; i++) {
		if (fini_fns[i] != NULL) {
			fini_fns[i]();
		}
	}
	z_drop(z_move(g->node_token));
	z_drop(z_move(g->session));

	memset(g, 0, sizeof(*g));
	memset(fini_fns, 0, sizeof(fini_fns));
}
