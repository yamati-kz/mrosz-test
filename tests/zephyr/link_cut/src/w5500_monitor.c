/*
 * 受信が 2.5 秒以上止まったとき（と、60 秒ごとに 1 回）、W5500 と TCP の状態を出す。読むだけで、状態は変えない
 *
 * MON     : int=割り込みの線、ir=S0_IR、rsr=読み残し、fsr=送信の空き、sem=tx_sem/int_sem
 * MON  if : ipv4=受信/破棄 のパケット数
 * MON  tcp: st=状態、total と unacked=送信待ちと確認待ち
 */
#include <zephyr/kernel.h>
#include <zephyr/net/net_if.h>
#include <zephyr/sys/byteorder.h>
#include "eth_wiznet.h"
#include "eth_w5500_priv.h"
#include "tcp_internal.h"

static volatile int64_t last_got;

static uint32_t rd(const struct device *d, uint32_t a, int n)
{
	uint8_t b[2] = {0};

	if (wiznet_read(d, a, b, n) < 0) {
		return 0xdead;
	}
	return n == 1 ? b[0] : sys_get_be16(b);
}

static void tcp_cb(struct tcp *c, void *u)
{
	ARG_UNUSED(u);
	printk("MON  tcp st=%d total=%u unacked=%d retries=%u win=%u rwin=%u seq=%u ack=%u timer=%d ms\n", c->state,
	       (unsigned int)c->send_data_total, c->unacked_len, c->send_data_retries, c->send_win, c->recv_win,
	       c->seq, c->ack, (int)k_ticks_to_ms_floor32(k_work_delayable_remaining_get(&c->send_data_timer)));
}

static void mon(void *a, void *b, void *c)
{
	const struct device *d = DEVICE_DT_GET(DT_NODELABEL(eth_w5500));
	const struct wiznet_config *cfg = d->config;
	struct wiznet_runtime *rt = d->data;
	struct net_if *i = net_if_get_default();
	int n = 0;

	while (true) {
		k_msleep(1000);
		int64_t age = k_uptime_get() - last_got;

		if (age < 2500 && ++n % 60) {
			continue;
		}
		printk("MON up=%lld age=%lld int=%d ir=%02x rsr=%u fsr=%u rxrd=%u txwr=%u txrd=%u phy=%02x simr=%02x cr=%02x "
		       "sem=%u/%u\n",
		       k_uptime_get(), age, gpio_pin_get_dt(&cfg->interrupt), rd(d, W5500_S0_IR, 1),
		       rd(d, W5500_S0_RX_RSR, 2), rd(d, W5500_S0_TX_FSR, 2), rd(d, W5500_S0_RX_RD, 2),
		       rd(d, W5500_S0_TX_WR, 2), rd(d, W5500_S0_TX_RD, 2), rd(d, W5500_PHYCFGR, 1), rd(d, W5500_SIMR, 1),
		       rd(d, W5500_S0_CR, 1), k_sem_count_get(&rt->tx_sem), k_sem_count_get(&rt->int_sem));
		printk("MON  if rx=%u tx=%u ipv4=%u/%u resent=%u segdrop=%u rexmit=%u\n",
		       (unsigned int)i->stats.bytes.received, (unsigned int)i->stats.bytes.sent, i->stats.ipv4.recv,
		       i->stats.ipv4.drop, i->stats.tcp.resent, i->stats.tcp.seg_drop, i->stats.tcp.rexmit);
		net_tcp_foreach(tcp_cb, NULL);
	}
}

K_THREAD_STACK_DEFINE(mon_stack, 2560);
static struct k_thread mon_thread;

void w5500_monitor_received(void)
{
	last_got = k_uptime_get();
}

void w5500_monitor_start(void)
{
	last_got = k_uptime_get();
	k_thread_create(&mon_thread, mon_stack, K_THREAD_STACK_SIZEOF(mon_stack), mon, NULL, NULL, NULL, 7, 0, K_NO_WAIT);
}
