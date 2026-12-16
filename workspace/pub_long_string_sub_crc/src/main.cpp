/*
 * pub_long_string_sub_crc: mros2-mbed の pub_long_string_sub_crc と同じ動作
 *   - 長い std_msgs/msg/String（long_text.txt）を /to_linux へ 1 秒周期で publish する
 *   - ROS 2 側が受信した文字列の CRC32 を計算し、std_msgs/msg/UInt32 として /to_stm へ返す
 *   - 返ってきた CRC を、マイコン側で計算した値と比べて、OK / NG を表示する
 *
 * 1 回の publish が zenoh-pico のバッチサイズを超えるため、メッセージの分割（フラグメント）の確認になる。
 * ROS 2 側は host/sub_long_string_pub_crc.py を使う。
 *
 * long_text.txt と CRC32 の実装は mros2-mbed のサンプル（Copyright (c) 2022 smorita_emb、Apache-2.0）から。
 * CRC32 は https://github.com/aeldidi/crc32/blob/master/src/crc32.c を元にしている。
 */
#include <chrono>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <string>

#include <zephyr/kernel.h>

#include "rclcpp/rclcpp.hpp"
#include "std_msgs/msg/string.hpp"
#include "std_msgs/msg/u_int32.hpp"

#include "mros_z-platform.h"

using namespace std::chrono_literals;
using std::placeholders::_1;

static uint32_t crc32_for_byte(uint32_t byte)
{
	const uint32_t polynomial = 0xEDB88320L;
	uint32_t result = byte;

	for (size_t i = 0; i < 8; i++) {
		result = (result >> 1) ^ (result & 1) * polynomial;
	}
	return result;
}

static uint32_t crc32(const void *input, size_t size)
{
	const uint8_t *current = static_cast<const uint8_t *>(input);
	uint32_t result = 0xFFFFFFFF;

	for (size_t i = 0; i < size; i++) {
		result ^= current[i];
		result = crc32_for_byte(result);
	}
	return ~result;
}

static const char long_text[] =
#include "long_text.txt"
	;

/* mros2-mbed と同じく、全体の 1/4（約 4 KB）を送る。バッチサイズ（既定 2 KB 前後）より大きいので分割される */
#ifdef LONG_TEXT_SIZE /* 切り分け用: west build ... -DEXTRA_CXXFLAGS=-DLONG_TEXT_SIZE=1500 */
static const size_t text_size = LONG_TEXT_SIZE;
#else
static const size_t text_size = sizeof(long_text) / 4;
#endif

class LongStringCrc : public rclcpp::Node {
public:
	LongStringCrc() : Node("mros_z_node")
	{
		publisher_ = this->create_publisher<std_msgs::msg::String>("to_linux", 1);
		subscription_ = this->create_subscription<std_msgs::msg::UInt32>(
			"to_stm", 10, std::bind(&LongStringCrc::on_crc, this, _1));
		expected_ = crc32(long_text, text_size);
		timer_ = this->create_wall_timer(1000ms, std::bind(&LongStringCrc::on_timer, this));
	}

	bool ready() const { return publisher_ != nullptr && subscription_ != nullptr; }

private:
	void on_timer()
	{
		auto message = std_msgs::msg::String();

		message.data.assign(long_text, text_size);
		RCLCPP_INFO(this->get_logger(), "publishing message whose CRC(len=%u) is 0x%08x",
			    (unsigned)message.data.size(), (unsigned)expected_);
		publisher_->publish(message);
	}

	void on_crc(const std_msgs::msg::UInt32 &msg) const
	{
		if (msg.data == expected_) {
			RCLCPP_INFO(this->get_logger(), "CRC is OK: 0x%08x", (unsigned)msg.data);
		} else {
			RCLCPP_INFO(this->get_logger(), "CRC is NG: 0x%08x (expected 0x%08x)",
				    (unsigned)msg.data, (unsigned)expected_);
		}
	}

	rclcpp::Publisher<std_msgs::msg::String>::SharedPtr publisher_;
	rclcpp::Subscription<std_msgs::msg::UInt32>::SharedPtr subscription_;
	rclcpp::TimerBase::SharedPtr timer_;
	uint32_t expected_ = 0;
};

int main(void)
{
	int ret = mros_z_platform_network_connect();

	if (ret != 0) {
		return ret;
	}

	rclcpp::init(0, nullptr);
	if (!rclcpp::ok()) {
		return -1;
	}

	auto node = std::make_shared<LongStringCrc>();

	if (!node->ready()) {
		RCLCPP_ERROR(node->get_logger(), "create_publisher / create_subscription failed");
		return -1;
	}

	rclcpp::spin(node);
	rclcpp::shutdown();
	return 0;
}
