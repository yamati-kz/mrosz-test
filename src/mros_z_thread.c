/*
 * std::thread (include/mros_z/compat/thread) が使う、固定のワーカースレッド (#30)
 *
 * このツールチェーンの std::shared_ptr は、参照カウントがスレッド安全ではない。
 * ワーカーを呼び出し元（spin のスレッド）と同じ優先度にして、時分割を切ることで、
 * 参照カウントの更新の途中に、互いに切り替わらないようにする（1 コアが前提）。
 */
#include <errno.h>
#include <stdbool.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/util.h>

#include <mros_z/mros_z.h>

LOG_MODULE_DECLARE(mros_z, CONFIG_MROS_Z_LOG_LEVEL);

BUILD_ASSERT(!IS_ENABLED(CONFIG_TIMESLICING), "CONFIG_MROS_Z_THREADS needs CONFIG_TIMESLICING=n");

struct job {
	void (*fn)(void *arg);
	void *arg;
};

K_MSGQ_DEFINE(jobs, sizeof(struct job), 4, 4);
K_THREAD_STACK_ARRAY_DEFINE(stacks, CONFIG_MROS_Z_MAX_THREADS, CONFIG_MROS_Z_THREAD_STACK_SIZE);
static struct k_thread threads[CONFIG_MROS_Z_MAX_THREADS];
static K_MUTEX_DEFINE(start_lock);
static atomic_t busy;
static bool started;

static void worker(void *p1, void *p2, void *p3)
{
	struct job j;

	ARG_UNUSED(p1);
	ARG_UNUSED(p2);
	ARG_UNUSED(p3);

	for (;;) {
		k_msgq_get(&jobs, &j, K_FOREVER);
		atomic_inc(&busy);
		j.fn(j.arg);
		atomic_dec(&busy);
	}
}

int mros_z_thread_submit(void (*fn)(void *arg), void *arg)
{
	const struct job j = {.fn = fn, .arg = arg};

	k_mutex_lock(&start_lock, K_FOREVER);
	if (!started) {
		const int priority = k_thread_priority_get(k_current_get());

		for (int i = 0; i < CONFIG_MROS_Z_MAX_THREADS; i++) {
			k_thread_create(&threads[i], stacks[i], K_THREAD_STACK_SIZEOF(stacks[i]),
					worker, NULL, NULL, NULL, priority, 0, K_NO_WAIT);
		}
		started = true;
	}
	k_mutex_unlock(&start_lock);

	if (atomic_get(&busy) + k_msgq_num_used_get(&jobs) >= CONFIG_MROS_Z_MAX_THREADS) {
		LOG_WRN("all threads are busy; the new one starts later (CONFIG_MROS_Z_MAX_THREADS)");
	}
	return k_msgq_put(&jobs, &j, K_NO_WAIT) == 0 ? 0 : -EBUSY;
}
