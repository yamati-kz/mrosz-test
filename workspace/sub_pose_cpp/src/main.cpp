/* sub_pose_cpp: geometry_msgs/msg/Pose を /pose から受信する（mros2-mbed の sub_pose 相当） */
#include <memory>

#include "rclcpp/rclcpp.hpp"
#include "geometry_msgs/msg/pose.hpp"

int main(void)
{
	rclcpp::init(0, nullptr);
	if (!rclcpp::ok()) {
		return -1;
	}

	auto node = std::make_shared<rclcpp::Node>("mros_z_node");
	auto subscription = node->create_subscription<geometry_msgs::msg::Pose>(
		"pose", 10, [&](const geometry_msgs::msg::Pose &msg) {
			RCLCPP_INFO(node->get_logger(),
				    "I heard: position=(%.2f, %.2f, %.2f) orientation=(%.2f, %.2f, %.2f, %.2f)",
				    msg.position.x, msg.position.y, msg.position.z, msg.orientation.x,
				    msg.orientation.y, msg.orientation.z, msg.orientation.w);
		});

	if (!subscription) {
		RCLCPP_ERROR(node->get_logger(), "create_subscription failed");
		return -1;
	}

	rclcpp::spin(node);
	rclcpp::shutdown();
	return 0;
}
