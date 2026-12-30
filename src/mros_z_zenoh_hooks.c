/*
 * zenoh-pico 1.10.2 の問題を、zenoh-pico を変更せずに避ける
 *
 * リンカの --wrap（CMakeLists.txt）で、zenoh-pico の中のファイルをまたぐ関数呼び出しをここへ回す。
 * __real_xxx() は、zenoh-pico の元の関数。
 *
 *   __wrap__z_tcp_write                 送信が途中で切れる
 *   __wrap__z_link_recv_t_msg           つなぎ直しを断られても、つながったと扱う
 *   __wrap__z_tcp_read、
 *   __wrap__zp_unicast_read_task_fn     接続が閉じたこと、切れたことに気付かない
 *   __wrap__z_unicast_handle_transport_message  上限を超えた受信が、何も表示されずに捨てられる
 *   __wrap__z_handle_network_message、
 *   __wrap__z_interest_peer_disconnected        切れた相手の情報が残る（peer モード）
 *
 * zenoh-pico の内部の関数と構造体を使うので、zenoh-pico の版を上げるときは、それぞれの問題が直ったか、
 * 呼び出し方が変わっていないかを確かめる。本家向けの PR 案は Issue #83 にある。
 */
#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <zenoh-pico.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "zenoh-pico/link/transport/tcp.h"
#include "zenoh-pico/session/interest.h"
#include "zenoh-pico/session/liveliness.h"
#include "zenoh-pico/session/session.h"
#include "zenoh-pico/session/utils.h"
#include "zenoh-pico/transport/common/rx.h"
#include "zenoh-pico/transport/unicast/lease.h"
#include "zenoh-pico/transport/unicast/read.h"
#include "zenoh-pico/transport/unicast/rx.h"

LOG_MODULE_DECLARE(mros_z, CONFIG_MROS_Z_LOG_LEVEL);

#if ZENOH_PICO_MAJOR != 1 || ZENOH_PICO_MINOR != 10 || ZENOH_PICO_PATCH != 2
#error "mros_z_zenoh_hooks.c was written for zenoh-pico 1.10.2. Check every hook against this version."
#endif

/* ---- 送信が途中で切れる ---- */

size_t __real__z_tcp_write(_z_sys_net_socket_t sock, const uint8_t *ptr, size_t len);

/*
 * Zephyr の send() は、TCP の送信ウィンドウの残りに入る分だけを受け付けることがある。zenoh-pico は残りを
 * 捨てるので、メッセージの区切りがずれて接続が切れる。全部受け付けられるまで繰り返す。
 */
size_t __wrap__z_tcp_write(_z_sys_net_socket_t sock, const uint8_t *ptr, size_t len)
{
	size_t n = 0;

	while (n < len) {
		const size_t wb = __real__z_tcp_write(sock, &ptr[n], len - n);

		if (wb == 0 || wb == SIZE_MAX) {
			return SIZE_MAX;
		}
		n += wb;
	}
	return n;
}

/* ---- つなぎ直しを断られても、つながったと扱う ---- */

z_result_t __real__z_link_recv_t_msg(_z_transport_message_t *t_msg, const _z_link_t *zl,
				     _z_sys_net_socket_t *socket, z_clock_t recv_deadline);

/*
 * この関数は、接続を開くとき（INIT と OPEN のやりとり）だけに使われる。同じ ID の古い接続が残っている間、
 * ルータは CLOSE を返して断る。zenoh-pico は、OPEN の返事が CLOSE でも成功として扱うので、ここで失敗にする
 * （このエラーなら、zenoh-pico は 1 秒後にやり直す）。
 */
z_result_t __wrap__z_link_recv_t_msg(_z_transport_message_t *t_msg, const _z_link_t *zl,
				     _z_sys_net_socket_t *socket, z_clock_t recv_deadline)
{
	z_result_t ret = __real__z_link_recv_t_msg(t_msg, zl, socket, recv_deadline);

	if (ret == _Z_RES_OK && _Z_MID(t_msg->_header) == _Z_MID_T_CLOSE) {
		LOG_DBG("session refused by the remote (reason %u)",
			(unsigned int)t_msg->_body._close._reason);
		_z_t_msg_clear(t_msg);
		ret = _Z_ERR_TRANSPORT_OPEN_FAILED;
	}
	return ret;
}

/* ---- 接続が閉じたこと、切れたことに気付かない ---- */

/* 閉じられた、または使えなくなった TCP のソケット（なければ -1）。読むのも書くのも、zenoh-pico の read タスクのスレッド */
static int closed_fd = -1;

size_t __real__z_tcp_read(_z_sys_net_socket_t sock, uint8_t *ptr, size_t len);

/*
 * recv() の 0 は、相手が閉じたことを表す。ただし、バッファに空きがない（len が 0）ときも 0 が返る。
 * ネットワークが切れると、Zephyr は TCP の接続を閉じ、recv() は待たずに ENOTCONN などで失敗し続ける。
 * zenoh-pico は、これを受信のタイムアウトと区別せずにすぐ読み直すので、lease が切れるまで CPU を使い続け、
 * 優先度の低いスレッド（ESP32 の Wi-Fi ドライバ、ログ）が動けなくなる。
 */
size_t __wrap__z_tcp_read(_z_sys_net_socket_t sock, uint8_t *ptr, size_t len)
{
	const size_t rb = __real__z_tcp_read(sock, ptr, len);

	if ((rb == 0 && len > 0) ||
	    (rb == SIZE_MAX && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) {
		closed_fd = sock._fd;
	}
	return rb;
}

_z_fut_fn_result_t __real__zp_unicast_read_task_fn(void *ztu_arg, _z_executor_t *executor);

/* client で、接続が閉じられていたら、受信の失敗と同じようにセッションを開き直す */
_z_fut_fn_result_t __wrap__zp_unicast_read_task_fn(void *ztu_arg, _z_executor_t *executor)
{
	_z_transport_unicast_t *ztu = ztu_arg;

	closed_fd = -1;

	const _z_fut_fn_result_t ret = __real__zp_unicast_read_task_fn(ztu_arg, executor);

	if (closed_fd < 0 || ztu->_common._state != _Z_TRANSPORT_STATE_OPEN ||
	    _z_transport_common_get_session(&ztu->_common)->_mode != Z_WHATAMI_CLIENT ||
	    ztu->_common._link->_type != _Z_LINK_TYPE_TCP) {
		return ret;
	}

	const _z_transport_peer_unicast_t *peer = _z_transport_peer_unicast_slist_value(ztu->_peers);

	if (peer == NULL || peer->_socket._fd != closed_fd) {
		return ret;
	}
	LOG_INF("connection closed, reopening the session");
	return _zp_unicast_failed_result(ztu, executor);
}

/* ---- 上限を超えた受信が、何も表示されずに捨てられる ---- */

z_result_t __real__z_unicast_handle_transport_message(_z_transport_unicast_t *ztu,
						      _z_transport_message_t *t_msg,
						      _z_transport_peer_unicast_t *peer);

#if Z_FEATURE_FRAGMENTATION == 1
#define DROP_REPORT_INTERVAL_MS 5000

/* 呼ぶのは zenoh-pico の read タスクだけ */
static void report_dropped(void)
{
	static uint32_t dropped;
	static int64_t next_report;
	const int64_t now = k_uptime_get();

	dropped++;
	if (now >= next_report) {
		next_report = now + DROP_REPORT_INTERVAL_MS;
		LOG_ERR("received message dropped: larger than CONFIG_ZENOH_PICO_FRAG_MAX_SIZE (%u), "
			"%u dropped so far",
			(unsigned int)Z_FRAG_MAX_SIZE, (unsigned int)dropped);
	}
}
#endif

z_result_t __wrap__z_unicast_handle_transport_message(_z_transport_unicast_t *ztu,
						      _z_transport_message_t *t_msg,
						      _z_transport_peer_unicast_t *peer)
{
#if Z_FEATURE_FRAGMENTATION == 1
	if (_Z_MID(t_msg->_header) == _Z_MID_T_FRAGMENT) {
		/* 元の関数が t_msg を片付けるので、先に読んでおく */
		const bool reliable = _Z_HAS_FLAG(t_msg->_header, _Z_FLAG_T_FRAGMENT_R);
		const bool last = !_Z_HAS_FLAG(t_msg->_header, _Z_FLAG_T_FRAGMENT_M);
		const size_t part = t_msg->_body._fragment._payload.len;
		const uint8_t *state = reliable ? &peer->common._state_reliable
						: &peer->common._state_best_effort;
		const _z_wbuf_t *dbuf = reliable ? &peer->common._dbuf_reliable
						 : &peer->common._dbuf_best_effort;
		const uint8_t before = *state;
		const size_t have = (before == _Z_DBUF_STATE_INIT) ? _z_wbuf_len(dbuf) : 0;
		const z_result_t ret =
			__real__z_unicast_handle_transport_message(ztu, t_msg, peer);

		/*
		 * メッセージの途中で上限を超えたら、状態が OVERFLOW に変わる。最後の断片で超えたときは、
		 * 捨てたあとの状態（NULL）しか見えないので、大きさで判断する
		 */
		if ((before != _Z_DBUF_STATE_OVERFLOW && *state == _Z_DBUF_STATE_OVERFLOW) ||
		    (last && before == _Z_DBUF_STATE_INIT && have + part > Z_FRAG_MAX_SIZE)) {
			report_dropped();
		}
		return ret;
	}
#endif
	return __real__z_unicast_handle_transport_message(ztu, t_msg, peer);
}

/* ---- 切れた相手の情報が残る（peer モード） ---- */

#if defined(CONFIG_MROS_Z_MODE_PEER)
/*
 * 宣言（購読者、queryable、token）の番号は、相手ごとに振られる。zenoh-pico は、それを相手を区別せずに
 * 記録し、相手が切れても消さない。そこで、
 *   - 受信した宣言の番号の上位 8 ビットに相手の番号を入れ、相手どうしで重ならないようにする
 *   - 相手が切れたら、その相手の token を取り消し、宣言の記録を消す
 * 相手の番号は 1 から（0 は、表がいっぱいのとき。番号を変えない）。
 * peers は、zenoh-pico の read と lease のタスクから触る。
 */
#define PEER_SHIFT 24
#define MAX_PEERS  (Z_LISTEN_MAX_CONNECTION_NB + 6)

static const _z_transport_peer_common_t *peers[MAX_PEERS];
static K_MUTEX_DEFINE(peers_lock);

static uint32_t peer_bits(const _z_transport_peer_common_t *peer, bool add)
{
	int slot = -1;

	k_mutex_lock(&peers_lock, K_FOREVER);
	for (int i = 0; i < MAX_PEERS; i++) {
		if (peers[i] == peer) {
			slot = i;
			break;
		}
		if (peers[i] == NULL && slot < 0) {
			slot = i;
		}
	}
	if (slot >= 0 && peers[slot] != peer) {
		if (add) {
			peers[slot] = peer;
		} else {
			slot = -1;
		}
	}
	k_mutex_unlock(&peers_lock);
	return (uint32_t)(slot + 1) << PEER_SHIFT;
}

static uint32_t *remote_id(_z_declaration_t *decl)
{
	switch (decl->_tag) {
	case _Z_DECL_SUBSCRIBER:
		return &decl->_body._decl_subscriber._id;
	case _Z_UNDECL_SUBSCRIBER:
		return &decl->_body._undecl_subscriber._id;
	case _Z_DECL_QUERYABLE:
		return &decl->_body._decl_queryable._id;
	case _Z_UNDECL_QUERYABLE:
		return &decl->_body._undecl_queryable._id;
	case _Z_DECL_TOKEN:
		return &decl->_body._decl_token._id;
	case _Z_UNDECL_TOKEN:
		return &decl->_body._undecl_token._id;
	default:
		return NULL;
	}
}

z_result_t __real__z_handle_network_message(_z_transport_common_t *transport, _z_zenoh_message_t *msg,
					    _z_transport_peer_common_t *peer);

z_result_t __wrap__z_handle_network_message(_z_transport_common_t *transport, _z_zenoh_message_t *msg,
					    _z_transport_peer_common_t *peer)
{
	if (peer != NULL && msg->_tag == _Z_N_DECLARE) {
		uint32_t *id = remote_id(&msg->_body._declare._decl);

		if (id != NULL) {
			*id += peer_bits(peer, true);
		}
	}
	return __real__z_handle_network_message(transport, msg, peer);
}

#if Z_FEATURE_LIVELINESS == 1 && Z_FEATURE_SUBSCRIPTION == 1
static void undeclare_tokens(_z_session_t *zn, uint32_t bits)
{
	const _z_timestamp_t ts = _z_timestamp_null();

	for (;;) {
		bool found = false;
		uint32_t id = 0;

		if (_z_session_mutex_lock_if_open(zn) != _Z_RES_OK) {
			return;
		}
		_z_keyexpr_intmap_iterator_t it = _z_keyexpr_intmap_iterator_make(&zn->_remote_tokens);

		while (!found && _z_keyexpr_intmap_iterator_next(&it)) {
			id = (uint32_t)_z_keyexpr_intmap_iterator_key(&it);
			found = (id >> PEER_SHIFT) == (bits >> PEER_SHIFT);
		}
		_z_session_mutex_unlock(zn);
		if (!found) {
			return;
		}
		/* 記録から消してから、liveliness の購読者に知らせる */
		(void)_z_liveliness_process_remote_token_undeclare(zn, id, &ts);
	}
}
#endif

#if Z_FEATURE_INTEREST == 1
static bool same_peer(const _z_declare_data_t *left, const _z_declare_data_t *right)
{
	return left->_peer == right->_peer;
}

static void forget_declares(_z_session_t *zn, _z_transport_peer_common_t *peer)
{
	const _z_declare_data_t key = {._peer = peer};

	if (_z_session_mutex_lock_if_open(zn) != _Z_RES_OK) {
		return;
	}
	for (size_t n = _z_declare_data_slist_len(zn->_remote_declares); n > 0; n--) {
		zn->_remote_declares =
			_z_declare_data_slist_drop_first_filter(zn->_remote_declares, same_peer, &key);
	}
	_z_session_mutex_unlock(zn);
}
#endif

void __real__z_interest_peer_disconnected(_z_session_t *zn, _z_transport_peer_common_t *peer);

void __wrap__z_interest_peer_disconnected(_z_session_t *zn, _z_transport_peer_common_t *peer)
{
	const uint32_t bits = peer_bits(peer, false);

	__real__z_interest_peer_disconnected(zn, peer);
	if (bits != 0) {
#if Z_FEATURE_LIVELINESS == 1 && Z_FEATURE_SUBSCRIPTION == 1
		undeclare_tokens(zn, bits);
#endif
		k_mutex_lock(&peers_lock, K_FOREVER);
		peers[(bits >> PEER_SHIFT) - 1] = NULL;
		k_mutex_unlock(&peers_lock);
	}
#if Z_FEATURE_INTEREST == 1
	forget_declares(zn, peer);
#endif
}
#endif /* CONFIG_MROS_Z_MODE_PEER */
