/*
 * PC 上のテスト: Executor / SingleThreadedExecutor (#16)
 * 時刻は、スタブの g_now_ms を進めて作る。実行: tests/host/run.sh
 */
#include <cassert>
#include <chrono>
#include <cstdio>
#include <memory>

#include "rclcpp/rclcpp.hpp"

extern "C" {
int mros_z_init(const char *) { return 0; }
void mros_z_fini(void) {}
}

using namespace std::chrono_literals;

int main()
{
	rclcpp::init(0, nullptr);
	auto node = std::make_shared<rclcpp::Node>("mros_z_node");
	int ticks = 0;
	auto timer = node->create_wall_timer(100ms, [&] { ticks++; });

	rclcpp::executors::SingleThreadedExecutor executor;

	/* ノードを登録する前は、何も実行されない */
	g_now_ms = 100;
	executor.spin_some();
	assert(ticks == 0);

	/* add_node: 2 重に登録しても、1 回しか実行されない */
	executor.add_node(node);
	executor.add_node(node);
	executor.spin_some();
	assert(ticks == 1);

	/* spin_some: 期限が来ていなければ、待たずに戻って、何も実行しない */
	executor.spin_some();
	assert(ticks == 1);

	/* spin_once(0): 待たずに、期限の来たものを 1 回実行する */
	g_now_ms = 200;
	executor.spin_once(0ms);
	assert(ticks == 2);

	/* spin_once: 期限が来ていれば、待たずに実行して戻る（タイマの期限で起きた） */
	g_now_ms = 300;
	executor.spin_once();
	assert(ticks == 3);

	/* spin_once(timeout): 仕事がなければ、timeout で戻る（何も実行しない） */
	executor.spin_once(50ms);
	assert(ticks == 3);

	/* remove_node: 外したノードのタイマは、実行されない */
	g_now_ms = 400;
	executor.remove_node(node);
	executor.spin_some();
	assert(ticks == 3);

	/* spin: コールバックの中の cancel() で戻る */
	int spin_ticks = 0;
	auto node2 = std::make_shared<rclcpp::Node>("mros_z_node");
	auto timer2 = node2->create_wall_timer(100ms, [&] {
		spin_ticks++;
		executor.cancel();
	});
	executor.add_node(node2);
	g_now_ms = 600;
	executor.spin();
	assert(spin_ticks == 1);

	/* 2 つのノードを同じ Executor で回せる */
	executor.add_node(node);
	g_now_ms = 900;
	int before = ticks;
	executor.spin_some();
	assert(ticks == before + 1 && spin_ticks == 2);

	/* shutdown 後は、spin はすぐ戻る */
	rclcpp::shutdown();
	executor.spin();
	executor.spin_once();

	/* rclcpp::spin(node) は、shutdown 済みなら、すぐ戻る */
	rclcpp::spin(node);

	std::puts("TEST_EXECUTOR_OK");
	return 0;
}
