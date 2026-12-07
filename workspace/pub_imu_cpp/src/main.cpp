/* pub_imu_cpp: sensor_msgs/msg/Imu を /imu に 1 秒周期で publish する（固定長配列 float64[9] の確認用 #10） */
#include <chrono>
#include <memory>

#include "rclcpp/rclcpp.hpp"
#include "sensor_msgs/msg/imu.hpp"

using namespace std::chrono_literals;

int main(void)
{
	rclcpp::init(0, nullptr);
	if (!rclcpp::ok()) {
		return -1;
	}

	auto node = std::make_shared<rclcpp::Node>("mros_z_node");
	auto publisher = node->create_publisher<sensor_msgs::msg::Imu>("imu", 10);

	if (!publisher) {
		RCLCPP_ERROR(node->get_logger(), "create_publisher failed");
		return -1;
	}

	int count = 0;
	auto timer = node->create_wall_timer(1s, [&]() {
		sensor_msgs::msg::Imu msg;

		msg.header.stamp.sec = count;
		msg.header.frame_id = "imu_link";
		msg.orientation.w = 1.0;
		msg.linear_acceleration.z = 9.8;
		/* 添字の取り違えが分かるように、配列の要素を、添字に 0.1 を掛けた値にする */
		for (int i = 0; i < 9; i++) {
			msg.orientation_covariance[i] = 0.1 * i;
			msg.angular_velocity_covariance[i] = 1.0 + 0.1 * i;
			msg.linear_acceleration_covariance[i] = 2.0 + 0.1 * i;
		}
		count++;
		RCLCPP_INFO(node->get_logger(), "Publishing: imu #%d", count);
		publisher->publish(msg);
	});

	rclcpp::spin(node);
	rclcpp::shutdown();
	return 0;
}
