/*
 * MultiThreadedExecutor のテスト用の kernel.h。本物のスレッドを使い、実機と同じ切り替わり方をまねる:
 * 同時に動くのは 1 つのスレッドだけで、切り替わるのは、sleep、sem、mutex で待つときだけ
 * （実機は 1 コア、同じ優先度、CONFIG_TIMESLICING=n）。
 */
#pragma once
#include <limits.h>
#include <stddef.h>

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

typedef struct { long t; } k_timeout_t;
#define K_SECONDS(s) ((k_timeout_t){(long)((s)*1000L)})
#define K_MSEC(s) ((k_timeout_t){(long)(s)})
#define K_FOREVER ((k_timeout_t){-1})

inline std::mutex g_cpu;
inline std::condition_variable g_cv;
/* 動いているスレッドは g_cpu を持つ。main は cpu_enter() から始める */
inline void cpu_enter() { g_cpu.lock(); }
inline void cpu_leave() { g_cpu.unlock(); }

template <typename Pred> bool cpu_wait(k_timeout_t timeout, Pred pred)
{
	std::unique_lock<std::mutex> l(g_cpu, std::adopt_lock);
	bool ok = true;
	if (timeout.t < 0) g_cv.wait(l, pred);
	else ok = g_cv.wait_for(l, std::chrono::milliseconds(timeout.t), pred);
	l.release();
	return ok;
}

struct k_sem { unsigned c, lim; };
struct k_mutex { int depth; std::thread::id owner; };
inline void k_sem_init(k_sem *s, unsigned c, unsigned l) { s->c = c; s->lim = l; }
inline void k_sem_give(k_sem *s) { if (s->c < s->lim) s->c++; g_cv.notify_all(); }
inline int k_sem_take(k_sem *s, k_timeout_t t)
{
	if (!cpu_wait(t, [s] { return s->c > 0; })) return -11;
	s->c--;
	return 0;
}
inline void k_mutex_init(k_mutex *m) { m->depth = 0; }
inline int k_mutex_lock(k_mutex *m, k_timeout_t t)
{
	const auto me = std::this_thread::get_id();
	if (!cpu_wait(t, [m, me] { return m->depth == 0 || m->owner == me; })) return -11;
	m->owner = me;
	m->depth++;
	return 0;
}
inline int k_mutex_unlock(k_mutex *m) { if (--m->depth == 0) g_cv.notify_all(); return 0; }
inline int k_sleep(k_timeout_t t)
{
	cpu_leave();
	std::this_thread::sleep_for(std::chrono::milliseconds(t.t));
	cpu_enter();
	return 0;
}
inline long long k_uptime_get(void)
{
	static const auto start = std::chrono::steady_clock::now();
	return std::chrono::duration_cast<std::chrono::milliseconds>(
		       std::chrono::steady_clock::now() - start).count();
}
