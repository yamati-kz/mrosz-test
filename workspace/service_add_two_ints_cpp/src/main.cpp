/*
 * service_add_two_ints_cpp: rclcpp 互換 API で、example_interfaces/srv/AddTwoInts の
 * Service Server を提供する (#11)。ROS 2 チュートリアルの add_two_ints_server と同じ書き方。
 *
 * orin 側: ros2 service call /add_two_ints example_interfaces/srv/AddTwoInts "{a: 2, b: 3}"
 */
#include <memory>

#include <zephyr/kernel.h>

#include "rclcpp/rclcpp.hpp"
#include "example_interfaces/srv/add_two_ints.hpp"

#include "net_helper.h"

static void add(const std::shared_ptr<example_interfaces::srv::AddTwoInts::Request> request,
		std::shared_ptr<example_interfaces::srv::AddTwoInts::Response> response)
{
	response->sum = request->a + request->b;
	printk("[INFO] [rclcpp]: Incoming request\na: %lld b: %lld\n",
	       static_cast<long long>(request->a), static_cast<long long>(request->b));
	printk("[INFO] [rclcpp]: sending back response: [%lld]\n",
	       static_cast<long long>(response->sum));
}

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
	auto service = node->create_service<example_interfaces::srv::AddTwoInts>("add_two_ints", &add);

	if (!service) {
		RCLCPP_ERROR(node->get_logger(), "create_service failed");
		return -1;
	}

	RCLCPP_INFO(node->get_logger(), "Ready to add two ints.");
	rclcpp::spin(node);
	rclcpp::shutdown();
	return 0;
}
