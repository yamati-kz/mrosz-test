/*
 * parameter_cpp: rclcpp 互換 API のパラメータ (#18)。
 * declare_parameter / get_parameter / on_set_parameters_callback と、
 * ros2 param から操作できる Parameter Services。
 *
 * orin 側:
 *   ros2 param list /mros_z_node
 *   ros2 param get /mros_z_node my_parameter
 *   ros2 param set /mros_z_node my_parameter ROS
 *   ros2 param describe /mros_z_node count
 *   ros2 topic echo /parameter_events
 */
#include <chrono>
#include <memory>
#include <string>

#include <zephyr/kernel.h>

#include "rclcpp/rclcpp.hpp"

#include "net_helper.h"

using namespace std::chrono_literals;

/* 全スレッドの、スタックの大きさと余り（最大使用量の確認用） */
static void print_thread(const struct k_thread *thread, void *)
{
	size_t unused = 0;
	const char *name = k_thread_name_get(const_cast<struct k_thread *>(thread));

	k_thread_stack_space_get(thread, &unused);
	printk("[stack] %-16s size=%u unused=%u\n", name != nullptr && name[0] != '\0' ? name : "(no name)",
	       static_cast<unsigned int>(thread->stack_info.size), static_cast<unsigned int>(unused));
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

	auto node = rclcpp::Node::make_shared("mros_z_node");

	node->declare_parameter<std::string>("my_parameter", "world");

	rcl_interfaces::msg::ParameterDescriptor range;
	rcl_interfaces::msg::IntegerRange ir;

	ir.from_value = 0;
	ir.to_value = 100;
	ir.step = 1;
	range.description = "0 to 100";
	range.integer_range.push_back(ir);
	node->declare_parameter<int>("count", 10, range);
	node->declare_parameter<double>("gain", 0.5);
	node->declare_parameter<bool>("enabled", true);

		/* 変更を、コールバックで受け取れる（false を返せば拒否できる） */
	auto handle = node->add_on_set_parameters_callback(
		[](const std::vector<rclcpp::Parameter> &params) {
			rcl_interfaces::msg::SetParametersResult result;

			result.successful = true;
			for (const auto &p : params) {
				printk("[INFO] [rclcpp]: set %s\n", p.get_name().c_str());
			}
			return result;
		});

	auto timer = node->create_wall_timer(2s, [node]() {
		static int tick;

		if (++tick % 5 == 0) {
			k_thread_foreach_unlocked(print_thread, nullptr);
		}
		auto name = node->get_parameter("my_parameter").as_string();

		size_t unused = 0;

		k_thread_stack_space_get(k_current_get(), &unused);
		RCLCPP_INFO(node->get_logger(), "Hello %s! count=%d (stack unused: %u)", name.c_str(),
			    static_cast<int>(node->get_parameter("count").as_int()),
			    static_cast<unsigned int>(unused));
	});

	rclcpp::spin(node);
	rclcpp::shutdown();
	return 0;
}
