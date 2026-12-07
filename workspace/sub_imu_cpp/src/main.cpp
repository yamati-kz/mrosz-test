/* sub_imu_cpp: sensor_msgs/msg/Imu を /imu から受信する（固定長配列 float64[9] の確認用 #10） */
#include <memory>

#include "rclcpp/rclcpp.hpp"
#include "sensor_msgs/msg/imu.hpp"

int main(void)
{
	rclcpp::init(0, nullptr);
	if (!rclcpp::ok()) {
		return -1;
	}

	auto node = std::make_shared<rclcpp::Node>("mros_z_node");
	auto subscription = node->create_subscription<sensor_msgs::msg::Imu>(
		"imu", 10, [&](const sensor_msgs::msg::Imu &msg) {
			RCLCPP_INFO(node->get_logger(),
				    "I heard: frame=%s acc.z=%.2f o_cov[0]=%.2f o_cov[4]=%.2f o_cov[8]=%.2f "
				    "av_cov[8]=%.2f la_cov[8]=%.2f",
				    msg.header.frame_id.c_str(), msg.linear_acceleration.z,
				    msg.orientation_covariance[0], msg.orientation_covariance[4],
				    msg.orientation_covariance[8], msg.angular_velocity_covariance[8],
				    msg.linear_acceleration_covariance[8]);
		});

	if (!subscription) {
		RCLCPP_ERROR(node->get_logger(), "create_subscription failed");
		return -1;
	}

	rclcpp::spin(node);
	rclcpp::shutdown();
	return 0;
}
