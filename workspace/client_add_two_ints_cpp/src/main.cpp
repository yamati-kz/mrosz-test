/*
 * client_add_two_ints_cpp: rclcpp 互換 API で、example_interfaces/srv/AddTwoInts の
 * Service を呼び出す。1 秒ごとに呼び出し、成功と失敗の回数を表示する。
 *
 * orin 側: ros2 run demo_nodes_cpp add_two_ints_server
 */
#include <chrono>
#include <memory>

#include <zephyr/kernel.h>

#include "rclcpp/rclcpp.hpp"
#include "example_interfaces/srv/add_two_ints.hpp"

#include "net_helper.h"

using namespace std::chrono_literals;
using AddTwoInts = example_interfaces::srv::AddTwoInts;

/* 診断用（一時的）: zenoh-pico が使う k_malloc のヒープの使用量 */
#if defined(CONFIG_SYS_HEAP_RUNTIME_STATS)
#include <zephyr/sys/sys_heap.h>
extern struct k_heap _system_heap;

static int heap_used(void)
{
	struct sys_memory_stats stats = {};

	sys_heap_runtime_stats_get(&_system_heap.heap, &stats);
	return static_cast<int>(stats.allocated_bytes);
}
#else
static int heap_used(void) { return 0; }
#endif

int main(void)
{
	int ret = net_helper_wait_ipv4(K_SECONDS(60));

	if (ret != 0) {
		return ret;
	}

	rclcpp::init(0, nullptr);
	if (!rclcpp::ok()) {
		return -1;
	}

	std::shared_ptr<rclcpp::Node> node = rclcpp::Node::make_shared("mros_z_node");
	auto client = node->create_client<AddTwoInts>("add_two_ints");

	if (!client) {
		RCLCPP_ERROR(node->get_logger(), "create_client failed");
		return -1;
	}

	long long a = 2;
	unsigned int ok = 0;
	unsigned int ng = 0;

	while (rclcpp::ok()) {
		const int heap_start = heap_used();

		while (!client->wait_for_service(1s)) {
			if (!rclcpp::ok()) {
				return 0;
			}
			RCLCPP_INFO(node->get_logger(), "service not available, waiting again...");
		}

		k_sleep(K_MSEC(200)); /* 問い合わせの後片付けを待つ */

		const int heap_probed = heap_used();
		auto request = std::make_shared<AddTwoInts::Request>();

		request->a = a;
		request->b = 3;

		auto result = client->async_send_request(request);

		if (rclcpp::spin_until_future_complete(node, result, 5s) ==
			    rclcpp::FutureReturnCode::SUCCESS &&
		    result.get()->sum == a + 3) {
			ok++;
			printk("[INFO] [mros_z_node]: %lld + 3 = %lld (ok %u, ng %u)\n", a,
			       static_cast<long long>(result.get()->sum), ok, ng);
		} else {
			ng++;
			printk("[ERROR] [mros_z_node]: call failed: %lld + 3 (ok %u, ng %u)\n", a, ok,
			       ng);
		}
		a++;
		k_sleep(K_MSEC(800));
		printk("  heap used %d (probe %+d, call %+d)\n", heap_used(), heap_probed - heap_start,
		       heap_used() - heap_probed);
	}

	rclcpp::shutdown();
	return 0;
}
