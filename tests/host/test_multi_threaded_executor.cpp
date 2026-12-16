/*
 * PC 上のテスト: MultiThreadedExecutor と CallbackGroup
 * 本物のスレッドで動かす（stub_mt/zephyr/kernel.h）。実行: tests/host/run.sh
 */
#undef NDEBUG
#include <cassert>
#include <chrono>
#include <cstdio>
#include <memory>
#include <thread>
#include <vector>

#include "rclcpp/rclcpp.hpp"
#include "std_msgs/msg/string.hpp"

static mros_z_raw_cb_t g_sub_cb;
static void *g_sub_arg;
static int g_workers;

extern "C" {
int mros_z_init(const char *) { return 0; }
void mros_z_fini(void) {}
int mros_z_thread_submit(void (*fn)(void *), void *arg)
{
	g_workers++;
	std::thread([fn, arg] {
		cpu_enter();
		fn(arg);
		cpu_leave();
	}).detach();
	return 0;
}
mros_z_subscription_t *mros_z_create_subscription_qos(const char *, const char *, const char *,
						      const mros_z_qos_t *,
						      mros_z_raw_cb_t cb, void *arg)
{
	g_sub_cb = cb;
	g_sub_arg = arg;
	return reinterpret_cast<mros_z_subscription_t *>(1);
}
}

using namespace std::chrono_literals;
using rclcpp::CallbackGroupType;

static void sleep_ms(int ms) { k_sleep(K_MSEC(ms)); }

/* 同時に動いている数の最大を数える */
struct Counter {
	int running = 0, max = 0, calls = 0;
	void run(int ms)
	{
		calls++;
		if (++running > max) max = running;
		sleep_ms(ms);
		running--;
	}
};

static void receive(int n)
{
	static const uint8_t cdr[] = {0, 1, 0, 0, 2, 0, 0, 0, 'a', 0};

	for (int i = 0; i < n; i++) {
		g_sub_cb(cdr, sizeof(cdr), g_sub_arg);
	}
}

/* ms の間 spin して、かかった時間を返す */
static long long spin_for(rclcpp::Executor &executor, int ms)
{
	std::thread stopper([&] {
		std::this_thread::sleep_for(std::chrono::milliseconds(ms));
		cpu_enter();
		executor.cancel();
		cpu_leave();
	});
	const long long start = k_uptime_get();

	executor.spin();
	const long long took = k_uptime_get() - start;

	cpu_leave();
	stopper.join();
	cpu_enter();
	return took;
}

int main()
{
	cpu_enter();
	rclcpp::init(0, nullptr);

	/* スレッドの数。spin を呼んだスレッドも含む。多すぎる指定は減らす */
	assert(rclcpp::executors::MultiThreadedExecutor().get_number_of_threads() == 3);
	assert(rclcpp::executors::MultiThreadedExecutor(rclcpp::ExecutorOptions(), 2)
		       .get_number_of_threads() == 2);
	assert(rclcpp::executors::MultiThreadedExecutor(rclcpp::ExecutorOptions(), 99)
		       .get_number_of_threads() == 3);

	/* 1. 既定のグループ: 同時には動かない（ROS 2 と同じ） */
	{
		auto node = std::make_shared<rclcpp::Node>("mros_z_node");
		Counter c;
		auto t1 = node->create_wall_timer(20ms, [&] { c.run(60); });
		auto t2 = node->create_wall_timer(20ms, [&] { c.run(60); });
		rclcpp::executors::MultiThreadedExecutor executor;

		executor.add_node(node);
		spin_for(executor, 500);
		assert(c.max == 1);
		assert(c.calls >= 5);
		assert(g_workers == 2);
		assert(c.running == 0); /* spin は、実行中のコールバックが終わってから戻る */
	}

	/* 2. 別のグループ: 長いコールバックの間も、ほかのタイマが周期どおりに動く */
	{
		auto node = std::make_shared<rclcpp::Node>("mros_z_node");
		auto slow_group = node->create_callback_group(CallbackGroupType::MutuallyExclusive);
		Counter slow;
		int fast = 0;
		auto t1 = node->create_wall_timer(50ms, [&] { slow.run(300); }, slow_group);
		auto t2 = node->create_wall_timer(20ms, [&] { fast++; });
		rclcpp::executors::MultiThreadedExecutor executor;

		executor.add_node(node);
		spin_for(executor, 600);
		assert(slow.max == 1);
		assert(fast >= 20); /* 1 スレッドなら 2〜4 回 */

		/* 比較: 同じノードを 1 スレッドで回すと、長いコールバックに待たされる */
		rclcpp::executors::SingleThreadedExecutor single;

		fast = 0;
		single.add_node(node);
		spin_for(single, 600);
		assert(fast <= 6);
	}

	/* 3. Reentrant: 同じ Subscription のコールバックも、スレッドの数まで同時に動く */
	{
		auto node = std::make_shared<rclcpp::Node>("mros_z_node");
		rclcpp::SubscriptionOptions options;
		Counter c;

		options.callback_group = node->create_callback_group(CallbackGroupType::Reentrant);
		auto sub = node->create_subscription<std_msgs::msg::String>(
			"t", 10, [&](const std_msgs::msg::String &) { c.run(100); }, options);
		rclcpp::executors::MultiThreadedExecutor executor;

		executor.add_node(node);
		receive(6);
		spin_for(executor, 400);
		assert(c.calls == 6 && c.max == 3);
	}

	/* 4. 排他のグループで、実行中に届いたメッセージも、終わったらすぐ実行される */
	{
		auto node = std::make_shared<rclcpp::Node>("mros_z_node");
		std::vector<long long> at;
		auto sub = node->create_subscription<std_msgs::msg::String>(
			"t", 10, [&](const std_msgs::msg::String &) { at.push_back(k_uptime_get()); });
		long long end = 0;
		auto timer = node->create_wall_timer(10ms, [&] {
			if (end == 0) {
				receive(1);
				sleep_ms(130);
				end = k_uptime_get();
			}
		});
		rclcpp::executors::MultiThreadedExecutor executor;

		executor.add_node(node);
		spin_for(executor, 300);
		assert(at.size() == 1 && at[0] >= end && at[0] - end <= 20);
	}

	/* 5. コールバックの中で、タイマを足しても壊れない。cancel も中から呼べる */
	{
		auto node = std::make_shared<rclcpp::Node>("mros_z_node");
		auto group = node->create_callback_group(CallbackGroupType::Reentrant);
		rclcpp::executors::MultiThreadedExecutor executor;
		std::vector<rclcpp::TimerBase::SharedPtr> added;
		int ticks = 0;
		auto timer = node->create_wall_timer(5ms, [&] {
			sleep_ms(3);
			if (added.size() < 20) {
				added.push_back(node->create_wall_timer(1ms, [&] { ticks++; }, group));
			} else {
				executor.cancel();
			}
		}, group);

		executor.add_node(node);
		executor.spin();
		assert(added.size() >= 20 && ticks > 20);
	}

	/* shutdown で、すべてのスレッドが終わって戻る */
	{
		auto node = std::make_shared<rclcpp::Node>("mros_z_node");
		auto timer = node->create_wall_timer(10ms, [] { rclcpp::shutdown(); });
		rclcpp::executors::MultiThreadedExecutor executor;

		executor.add_node(node);
		executor.spin();
		assert(!rclcpp::ok());
	}
	cpu_leave();
	std::puts("TEST_MULTI_THREADED_EXECUTOR_OK");
	return 0;
}
