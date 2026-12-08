/*
 * client_add_two_ints_cpp: rclcpp 互換 API で、example_interfaces/srv/AddTwoInts の
 * Service を呼び出す。1 秒ごとに呼び出し、結果を表示する。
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

	while (rclcpp::ok()) {
		while (!client->wait_for_service(1s)) {
			if (!rclcpp::ok()) {
				return 0;
			}
			RCLCPP_INFO(node->get_logger(), "service not available, waiting again...");
		}

		auto request = std::make_shared<AddTwoInts::Request>();

		request->a = a;
		request->b = 3;

		auto result = client->async_send_request(request);

		if (rclcpp::spin_until_future_complete(node, result, 5s) ==
			    rclcpp::FutureReturnCode::SUCCESS &&
		    result.get()->sum == a + 3) {
			printk("[INFO] [mros_z_node]: %lld + 3 = %lld\n", a,
			       static_cast<long long>(result.get()->sum));
		} else {
			printk("[ERROR] [mros_z_node]: call failed: %lld + 3\n", a);
		}
		a++;
		k_sleep(K_SECONDS(1));
	}

	rclcpp::shutdown();
	return 0;
}
