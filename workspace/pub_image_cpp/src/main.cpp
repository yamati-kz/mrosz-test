/*
 * pub_image_cpp: sensor_msgs/msg/Image（mono8、32x24）を /image に 1 秒周期で publish する
 * （mros2-mbed の pub_camera_image 相当。画像は縦のグラデーションが毎回ずれていくテストパターン）
 *
 * 大きな画像は、zenoh-pico のバッチサイズ（Z_BATCH_*）や RAM の調整が必要になる。まずは小さい画像で確認する。
 */
#include <chrono>
#include <memory>

#include <zephyr/kernel.h>

#include "rclcpp/rclcpp.hpp"
#include "sensor_msgs/msg/image.hpp"

using namespace std::chrono_literals;

static constexpr uint32_t kWidth = 32;
static constexpr uint32_t kHeight = 24;

int main(void)
{
	rclcpp::init(0, nullptr);
	if (!rclcpp::ok()) {
		return -1;
	}

	auto node = std::make_shared<rclcpp::Node>("mros_z_node");
	auto publisher = node->create_publisher<sensor_msgs::msg::Image>("image", 10);

	if (!publisher) {
		RCLCPP_ERROR(node->get_logger(), "create_publisher failed");
		return -1;
	}

	int count = 0;
	auto timer = node->create_wall_timer(1s, [&]() {
		sensor_msgs::msg::Image msg;
		int64_t ms = k_uptime_get();

		msg.header.stamp.sec = static_cast<int32_t>(ms / 1000);
		msg.header.stamp.nanosec = static_cast<uint32_t>((ms % 1000) * 1000000);
		msg.header.frame_id = "camera";
		msg.height = kHeight;
		msg.width = kWidth;
		msg.encoding = "mono8";
		msg.is_bigendian = 0;
		msg.step = kWidth;
		msg.data.resize(kWidth * kHeight);
		for (uint32_t y = 0; y < kHeight; y++) {
			for (uint32_t x = 0; x < kWidth; x++) {
				msg.data[y * kWidth + x] = static_cast<uint8_t>((y * 10 + count * 16) & 0xff);
			}
		}
		count++;
		RCLCPP_INFO(node->get_logger(), "Publishing: image %ux%u (%u bytes)", (unsigned)kWidth,
			    (unsigned)kHeight, (unsigned)msg.data.size());
		publisher->publish(msg);
	});

	rclcpp::spin(node);
	rclcpp::shutdown();
	return 0;
}
