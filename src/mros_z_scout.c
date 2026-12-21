/*
 * scouting への返事 (#63)
 *
 * zenoh-pico 1.10.2 には、Scout を受けて Hello を返す機能がない。peer モードのボードを
 * ほかのボードや ROS 2 のノードが scouting で見つけられるように、mros-z の側で
 * udp/224.0.0.224:7446 の Scout を受け、listen している locator を Hello で返す。
 *
 * - Scout と Hello の組み立てと読み取りは、zenoh-pico の内部の関数を使う（更新のときは確認する）
 * - マルチキャストのグループには、zenoh-pico ではなく Zephyr のソケットで参加する
 *   （zenoh-pico の Zephyr 版は、参加の条件が逆になっている。本家 PR #1364）
 * - Hello は、Scout の送り元へユニキャストで返す（zenoh-pico と zenohd の探す側は、これを受ける）
 */
#include <errno.h>
#include <string.h>

#include <zenoh-pico.h>
#include <zenoh-pico/link/endpoint.h>
#include <zenoh-pico/protocol/codec/transport.h>
#include <zenoh-pico/protocol/definitions/transport.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/net/net_if.h>
#include <zephyr/net/net_ip.h>
#include <zephyr/net/socket.h>

#include "mros_z_scout.h"

LOG_MODULE_DECLARE(mros_z, CONFIG_MROS_Z_LOG_LEVEL);

#define SCOUT_GROUP "224.0.0.224"
#define SCOUT_PORT 7446
#define SCOUT_BUF_LEN 128
#define HELLO_BUF_LEN 128
#define LOCATOR_LEN 64

static K_THREAD_STACK_DEFINE(scout_stack, CONFIG_MROS_Z_SCOUTING_ANSWER_STACK_SIZE);
static struct k_thread scout_thread;
static K_MUTEX_DEFINE(scout_lock);
static bool scout_started;
static _z_id_t scout_zid;

/*
 * "tcp/0.0.0.0:7447" のように、どのアドレスでも受ける listen の locator は、
 * 相手がつなげるように、ボードの IP に置き換える
 */
static int build_locator(char *buf, size_t len)
{
	static const char any[] = "0.0.0.0:";
	const char *listen = CONFIG_MROS_Z_LISTEN_LOCATOR;
	const char *slash = strchr(listen, '/');

	if (slash == NULL) {
		return -EINVAL;
	}
	if (strncmp(slash + 1, any, sizeof(any) - 1) != 0) {
		int ret = snprintk(buf, len, "%s", listen);

		return (ret < 0 || (size_t)ret >= len) ? -ENOMEM : 0;
	}

	struct net_if *iface = net_if_get_default();
	struct net_in_addr *addr =
		iface ? net_if_ipv4_get_global_addr(iface, NET_ADDR_PREFERRED) : NULL;
	char ip[NET_INET_ADDRSTRLEN];

	if (addr == NULL || net_addr_ntop(NET_AF_INET, addr, ip, sizeof(ip)) == NULL) {
		return -ENETDOWN;
	}

	int ret = snprintk(buf, len, "%.*s/%s:%s", (int)(slash - listen), listen, ip,
			   slash + sizeof(any));

	return (ret < 0 || (size_t)ret >= len) ? -ENOMEM : 0;
}

/* Hello を組み立てて、wbuf の中身を out に写す。戻り値は長さ（負ならエラー） */
static int build_hello(uint8_t *out, size_t out_len, const char *locator)
{
	_z_locator_array_t locators = _z_locator_array_make(1);

	if (_z_locator_array_len(&locators) != 1) {
		return -ENOMEM;
	}

	_z_string_t s = _z_string_alias_str(locator);

	if (_z_locator_from_string(_z_locator_array_get(&locators, 0), &s) != _Z_RES_OK) {
		/* 中身は未初期化なので、配列の領域だけ返す */
		z_free(locators._val);
		return -EINVAL;
	}

	k_mutex_lock(&scout_lock, K_FOREVER);
	_z_id_t zid = scout_zid;

	k_mutex_unlock(&scout_lock);

	_z_scouting_message_t hello = _z_s_msg_make_hello(Z_WHATAMI_PEER, zid, locators);
	_z_wbuf_t wbuf = _z_wbuf_make(HELLO_BUF_LEN, false);
	int ret = -ENOMEM;

	if (_z_wbuf_capacity(&wbuf) == HELLO_BUF_LEN &&
	    _z_scouting_message_encode(&wbuf, &hello) == _Z_RES_OK) {
		/* 伸びない wbuf なので、中身は 1 つの iosli に入っている */
		const _z_iosli_t *ios = _z_wbuf_get_iosli(&wbuf, 0);
		size_t len = _z_wbuf_len(&wbuf);

		if (len <= out_len) {
			memcpy(out, ios->_buf + ios->_r_pos, len);
			ret = (int)len;
		}
	}
	_z_wbuf_clear(&wbuf);
	_z_s_msg_clear(&hello); /* locators も解放される */
	return ret;
}

/* Scout で、peer を探しているなら true */
static bool is_scout_for_peer(const uint8_t *buf, size_t len)
{
	_z_zbuf_t zbuf = _z_slice_as_zbuf(_z_slice_alias_buf(buf, len));
	_z_scouting_message_t msg;

	if (_z_scouting_message_decode(&msg, &zbuf) != _Z_RES_OK) {
		return false;
	}

	bool ret = _Z_MID(msg._header) == _Z_MID_SCOUT && (msg._body._scout._what & Z_WHAT_PEER);

	_z_s_msg_clear(&msg);
	return ret;
}

static int open_socket(void)
{
	int fd = zsock_socket(NET_AF_INET, NET_SOCK_DGRAM, NET_IPPROTO_UDP);

	if (fd < 0) {
		return -errno;
	}

	struct net_sockaddr_in addr = {
		.sin_family = NET_AF_INET,
		.sin_port = net_htons(SCOUT_PORT),
		.sin_addr.s_addr = NET_INADDR_ANY,
	};
	struct net_ip_mreqn mreq = {0};
	int ret = 0;

	if (zsock_bind(fd, (struct net_sockaddr *)&addr, sizeof(addr)) < 0) {
		ret = -errno;
		LOG_ERR("scouting answer: bind to port %d failed (%d)", SCOUT_PORT, ret);
	} else if (net_addr_pton(NET_AF_INET, SCOUT_GROUP, &mreq.imr_multiaddr) < 0 ||
		   zsock_setsockopt(fd, NET_IPPROTO_IP, ZSOCK_IP_ADD_MEMBERSHIP, &mreq,
				    sizeof(mreq)) < 0) {
		ret = -errno;
		LOG_ERR("scouting answer: joining %s failed (%d)", SCOUT_GROUP, ret);
	}
	if (ret < 0) {
		zsock_close(fd);
		return ret;
	}
	return fd;
}

static void scout_thread_fn(void *p1, void *p2, void *p3)
{
	ARG_UNUSED(p1);
	ARG_UNUSED(p2);
	ARG_UNUSED(p3);

	int fd = open_socket();

	if (fd < 0) {
		return;
	}
	LOG_INF("scouting answer: listening on udp/%s:%d", SCOUT_GROUP, SCOUT_PORT);

	static uint8_t rx[SCOUT_BUF_LEN];
	static uint8_t tx[HELLO_BUF_LEN];
	uint32_t answers = 0;

	for (;;) {
		struct net_sockaddr_in src;
		net_socklen_t src_len = sizeof(src);
		ssize_t n = zsock_recvfrom(fd, rx, sizeof(rx), 0, (struct net_sockaddr *)&src,
					   &src_len);

		if (n < 0) {
			LOG_ERR("scouting answer: recvfrom failed (%d)", -errno);
			k_sleep(K_SECONDS(1));
			continue;
		}
		if (!is_scout_for_peer(rx, (size_t)n)) {
			continue;
		}

		char locator[LOCATOR_LEN];
		int len = build_locator(locator, sizeof(locator));

		if (len == 0) {
			len = build_hello(tx, sizeof(tx), locator);
		}
		if (len < 0) {
			LOG_WRN("scouting answer: unable to build Hello (%d)", len);
			continue;
		}
		if (zsock_sendto(fd, tx, (size_t)len, 0, (struct net_sockaddr *)&src, src_len) < 0) {
			LOG_WRN("scouting answer: sendto failed (%d)", -errno);
			continue;
		}

		/* 探す側は 1 秒ごとに送り直すので、ログは最初の数回だけにする */
		if (answers < 3) {
			char ip[NET_INET_ADDRSTRLEN];

			net_addr_ntop(NET_AF_INET, &src.sin_addr, ip, sizeof(ip));
			LOG_INF("scouting answer: Hello (%s) to %s:%d", locator, ip,
				net_ntohs(src.sin_port));
		}
		answers++;
	}
}

int mros_z_scout_answer_start(const z_loaned_session_t *session)
{
	z_id_t id = z_info_zid(session);

	k_mutex_lock(&scout_lock, K_FOREVER);
	memcpy(scout_zid.id, id.id, sizeof(scout_zid.id));
	k_mutex_unlock(&scout_lock);

	/* mros_z_fini() のあとの init では、zid だけ入れ替えて、同じスレッドを使い続ける */
	if (!scout_started) {
		scout_started = true;
		k_thread_create(&scout_thread, scout_stack, K_THREAD_STACK_SIZEOF(scout_stack),
				scout_thread_fn, NULL, NULL, NULL,
				CONFIG_MROS_Z_SCOUTING_ANSWER_PRIORITY, 0, K_NO_WAIT);
		k_thread_name_set(&scout_thread, "mros_z_scout");
	}
	return 0;
}
