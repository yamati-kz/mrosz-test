/*
 * システムクロックの実際の周波数を、LSE（32.768 kHz の水晶）で測り、Zephyr のタイマを補正する (#20)
 *
 * NUCLEO-H743ZI2 の HSE は、ST-LINK が出す 8 MHz で、水晶ではないため 1% ほどずれる。
 * PLL の設定が正しくても CPU は 480 MHz にならず、k_timer や create_wall_timer の周期が同じだけずれる。
 *
 * 測り方: LSE で動かした LPTIM5 のカウンタが変わる瞬間を 2 回とらえ、その間の CPU のサイクル数を数える。
 * 割り込みを止めるのは、変わる瞬間を待つ間だけ（1 回に最大で約 31 us）。
 * 起動は待たせない（システムのワークキューで動かす）。LSE が動かないボードでは、補正せずに続ける。
 *
 * ST-LINK の 8 MHz は、数分の間にも 0.1% ほど動くので、測定と補正をくり返す。
 * 補正は、カーネルの変数 z_clock_hw_cycles_per_sec を書き換えるだけにする。SysTick のドライバ
 * （Zephyr 4.4.0 の cortex_m_systick.c）は、まだ通知していない分のサイクル数を tick に直すときだけ、
 * この値を使うので、途中で変えても、それまでの時刻には影響しない。
 * z_sys_clock_hw_cycles_per_sec_update() は使わない。起動からのサイクル数と周波数の積を 64 ビットで
 * 計算するので、480 MHz では起動から約 79 秒で桁あふれする。サイクル数の値も飛ぶ。
 */
#include <stdlib.h>

#include <soc.h>
#include <stm32_backup_domain.h>
#include <stm32_ll_bus.h>
#include <stm32_ll_lptim.h>
#include <stm32_ll_rcc.h>

#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys_clock.h>

LOG_MODULE_REGISTER(mros_z_clock, CONFIG_MROS_Z_LOG_LEVEL);

#define LSE_HZ          32768
#define NOMINAL_HZ      CONFIG_SYS_CLOCK_HW_CYCLES_PER_SEC
#define FIRST_WINDOW_MS 1000  /* 最初は、大きなずれを早く直す */
#define WINDOW_MS       10000
#define LSE_POLL_MS     50
#define LSE_TIMEOUT_MS  5000 /* データシートの起動時間は、標準で 2 秒 */
#define MAX_ERROR_HZ    (NOMINAL_HZ / 20) /* 5% を超えるずれは、測定の失敗とみなす */
#define EDGE_TIMEOUT    (NOMINAL_HZ / 10000) /* 100 us。LSE の 1 周期は約 31 us */

struct sample {
	uint64_t cycles;
	uint16_t lse;
};

static struct k_work_delayable work;
static struct sample start;
static bool corrected;
static enum { WAIT_LSE, MEASURE_START, MEASURE_END } state;

/* LPTIM のカウンタは CPU と非同期なので、続けて読んだ 2 回が同じ値になるまで読む */
static uint16_t read_lse_counter(void)
{
	uint32_t a = LL_LPTIM_GetCounter(LPTIM5);
	uint32_t b;

	while ((b = LL_LPTIM_GetCounter(LPTIM5)) != a) {
		a = b;
	}
	return (uint16_t)a;
}

/* LSE のカウンタが変わった瞬間の、CPU のサイクル数を得る */
static bool take_sample(struct sample *s)
{
	unsigned int key = irq_lock();
	uint64_t begin = k_cycle_get_64();
	uint16_t before = read_lse_counter();
	bool ok = true;

	do {
		s->lse = read_lse_counter();
		s->cycles = k_cycle_get_64();
		if (s->cycles - begin > EDGE_TIMEOUT) {
			ok = false;
			break;
		}
	} while (s->lse == before);
	irq_unlock(key);
	return ok;
}

static void counter_start(void)
{
	LL_RCC_SetLPTIMClockSource(LL_RCC_LPTIM345_CLKSOURCE_LSE);
	LL_APB4_GRP1_EnableClock(LL_APB4_GRP1_PERIPH_LPTIM5);
	LL_LPTIM_Enable(LPTIM5);
	LL_LPTIM_SetAutoReload(LPTIM5, 0xFFFF);
	LL_LPTIM_StartCounter(LPTIM5, LL_LPTIM_OPERATING_MODE_CONTINUOUS);
}

static void apply(const struct sample *end)
{
	extern unsigned int z_clock_hw_cycles_per_sec;
	int64_t cycles = (int64_t)(end->cycles - start.cycles);
	/* カウンタは 16 ビット（2 秒で一周）。一周した回数は、サイクル数から求める */
	int64_t lse = (uint16_t)(end->lse - start.lse);
	int64_t expected = cycles * LSE_HZ / sys_clock_hw_cycles_per_sec();

	lse += DIV_ROUND_CLOSEST(expected - lse, 0x10000) * 0x10000;
	if (lse <= 0) {
		LOG_WRN("clock calibration failed");
		return;
	}

	int64_t measured = cycles * LSE_HZ / lse;
	int64_t diff = measured - NOMINAL_HZ;

	if (llabs(diff) > MAX_ERROR_HZ) {
		LOG_WRN("clock calibration ignored: measured %lld Hz", measured);
		return;
	}

	/* SysTick のドライバは 1 tick のサイクル数を整数に切り捨てるので、先に丸めておく */
	uint32_t hz = DIV_ROUND_CLOSEST((uint32_t)measured, CONFIG_SYS_CLOCK_TICKS_PER_SEC) *
		      CONFIG_SYS_CLOCK_TICKS_PER_SEC;
	int ppm = (int)(diff * 1000000 / NOMINAL_HZ);
	unsigned int key = irq_lock();

	z_clock_hw_cycles_per_sec = hz;
	irq_unlock(key);

	if (!corrected) {
		corrected = true;
		LOG_INF("system clock: %u Hz (%+d ppm), timer corrected", (uint32_t)measured, ppm);
	} else {
		LOG_DBG("system clock: %u Hz (%+d ppm)", (uint32_t)measured, ppm);
	}
}

static void calib_work(struct k_work *w)
{
	struct sample end;

	ARG_UNUSED(w);

	switch (state) {
	case WAIT_LSE:
		if (!LL_RCC_LSE_IsReady()) {
			if (k_uptime_get() > LSE_TIMEOUT_MS) {
				LOG_WRN("LSE does not start: system clock is not calibrated");
				return;
			}
			k_work_schedule(&work, K_MSEC(LSE_POLL_MS));
			return;
		}
		counter_start();
		state = MEASURE_START;
		/* LPTIM が数え始めるまで、LSE で数周期かかる */
		k_work_schedule(&work, K_MSEC(1));
		return;
	case MEASURE_START:
		if (!take_sample(&start)) {
			LOG_WRN("clock calibration failed: LPTIM5 does not count");
			return;
		}
		state = MEASURE_END;
		k_work_schedule(&work, K_MSEC(FIRST_WINDOW_MS));
		return;
	case MEASURE_END:
		if (!take_sample(&end)) {
			LOG_WRN("clock calibration failed: LPTIM5 does not count");
			return;
		}
		apply(&end);
		/* 終わりの点を、次の測定の始まりにする */
		start = end;
		k_work_schedule(&work, K_MSEC(WINDOW_MS));
		return;
	}
}

static int clock_calib_init(void)
{
	if (!LL_RCC_LSE_IsReady()) {
		stm32_backup_domain_enable_access();
		LL_RCC_LSE_Enable();
		stm32_backup_domain_disable_access();
	}
	k_work_init_delayable(&work, calib_work);
	k_work_schedule(&work, K_NO_WAIT);
	return 0;
}

SYS_INIT(clock_calib_init, APPLICATION, CONFIG_APPLICATION_INIT_PRIORITY);
