/*
 * mturtle_teleop_joy: mros2-mbed の mturtle_teleop_joy と同じ動作
 *   - ボードの A0 / A1 につないだアナログのジョイスティックを 100 ms ごとに読み、
 *     /turtle1/cmd_vel へ geometry_msgs/msg/Twist を publish する
 *       linear.x  = 10 * (A0 - 起動時の A0)
 *       angular.z = 10 * (A1 - 起動時の A0)   （中心値は、元のサンプルと同じく A0 の初期値を両軸に使う）
 *   - シリアルコンソール（115200 8N1）でキーを押すと「コンソールモード」になり、
 *     キーで決めた値を publish し続ける
 *       w/x: 前進 / 後退、a/d: 左 / 右に回転、s: 停止、q: ジョイスティックのモードに戻る
 * ROS 2 側は `ros2 run turtlesim turtlesim_node` で動かす。ROS 2 の /joy（sensor_msgs/Joy）は使わない。
 * mros2-mbed との差分:
 *   - キーは UART を uart_poll_in() で読む（元の poll(fds, 1, 0) と同じく、待たない）。
 *     100 ms の間に届いたキーは、届いた順にすべて処理する
 *   - 動作の確認用に、モードの切り替えとキー操作、10 秒ごとの publish 回数をログに出す
 */
#include <memory>

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/adc.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/kernel.h>

#include "rclcpp/rclcpp.hpp"
#include "geometry_msgs/msg/twist.hpp"

#include "mros_z-platform.h"

#define COEFF_LIN   10.0
#define COEFF_ANG   10.0
#define CONSOLE_LIN 0.5
#define CONSOLE_ANG 1.0
#define PERIOD_MS   100
#define STATUS_EVERY 100 /* publish 100 回（約 10 秒）ごとにログを出す */

static const struct adc_dt_spec adc_a0 = ADC_DT_SPEC_GET_BY_IDX(DT_PATH(zephyr_user), 0);
static const struct adc_dt_spec adc_a1 = ADC_DT_SPEC_GET_BY_IDX(DT_PATH(zephyr_user), 1);
static const struct device *const console_uart = DEVICE_DT_GET(DT_CHOSEN(zephyr_console));

/* mbed の AnalogIn::read() と同じく、0.0〜1.0 で返す（失敗したら負の値） */
static float analog_read(const struct adc_dt_spec *spec)
{
	uint16_t raw = 0;
	struct adc_sequence seq = {
		.buffer = &raw,
		.buffer_size = sizeof(raw),
	};

	if (adc_sequence_init_dt(spec, &seq) != 0 || adc_read_dt(spec, &seq) != 0) {
		return -1.0f;
	}
	return (float)raw / (float)((1U << spec->resolution) - 1U);
}

static bool analog_setup(const struct adc_dt_spec *spec)
{
	return adc_is_ready_dt(spec) && adc_channel_setup_dt(spec) == 0;
}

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

	auto node = std::make_shared<rclcpp::Node>("mros_z_node");
	auto logger = node->get_logger();
	auto publisher = node->create_publisher<geometry_msgs::msg::Twist>("turtle1/cmd_vel", 10);

	if (!publisher) {
		RCLCPP_ERROR(logger, "create_publisher failed");
		return -1;
	}
	if (!analog_setup(&adc_a0) || !analog_setup(&adc_a1)) {
		RCLCPP_ERROR(logger, "ADC setup failed");
		return -1;
	}
	if (!device_is_ready(console_uart)) {
		RCLCPP_ERROR(logger, "console UART is not ready");
		return -1;
	}

	RCLCPP_INFO(logger, "publish Twist msg to turtlesim according to the input from Joystick module");
	RCLCPP_INFO(logger, "to the enter console mode, hit (w|x|a|d|s) key");
	RCLCPP_INFO(logger, "[keymap in console mode]");
	RCLCPP_INFO(logger, "  w/x: go forward/back");
	RCLCPP_INFO(logger, "  a/d: turn left/right");
	RCLCPP_INFO(logger, "  s: stop");
	RCLCPP_INFO(logger, "  q: quit console mode and return to Joystick mode");

	const float initial_a = analog_read(&adc_a0);
	RCLCPP_INFO(logger, "joystick center (initial A0): %.3f", (double)initial_a);

	geometry_msgs::msg::Twist twist;
	bool console_mode = false;
	uint32_t count = 0;
	float a0 = 0.0f;
	float a1 = 0.0f;

	while (rclcpp::ok()) {
		unsigned char c;
		bool got_key = false;

		/* 届いているキーを、届いた順にすべて処理する（待たない） */
		while (uart_poll_in(console_uart, &c) == 0) {
			got_key = true;
			if (!console_mode) {
				console_mode = true;
				RCLCPP_INFO(logger, "enter console mode");
			}
			switch (c) {
			case 'w': twist.linear.x = CONSOLE_LIN; twist.angular.z = 0.0; break;
			case 'x': twist.linear.x = -CONSOLE_LIN; twist.angular.z = 0.0; break;
			case 'a': twist.angular.z = CONSOLE_ANG; break;
			case 'd': twist.angular.z = -CONSOLE_ANG; break;
			case 's': twist.linear.x = 0.0; twist.angular.z = 0.0; break;
			case 'q':
				twist.linear.x = 0.0;
				twist.angular.z = 0.0;
				console_mode = false;
				break;
			default:
				continue; /* ほかのキーは値を変えない（元と同じ） */
			}
			RCLCPP_INFO(logger, "key '%c': linear.x=%.2f angular.z=%.2f", c,
				    twist.linear.x, twist.angular.z);
			if (!console_mode) {
				RCLCPP_INFO(logger, "return to joystick mode");
			}
		}

		if (!console_mode && !got_key) {
			a0 = analog_read(&adc_a0);
			a1 = analog_read(&adc_a1);
			twist.linear.x = COEFF_LIN * (double)(a0 - initial_a);
			twist.angular.z = COEFF_ANG * (double)(a1 - initial_a);
		}

		publisher->publish(twist);
		count++;
		if (count % STATUS_EVERY == 0) {
			RCLCPP_INFO(logger, "published %u (%s mode) A0=%.3f A1=%.3f linear.x=%.3f angular.z=%.3f",
				    count, console_mode ? "console" : "joystick", (double)a0, (double)a1,
				    twist.linear.x, twist.angular.z);
		}
		k_msleep(PERIOD_MS);
	}

	rclcpp::shutdown();
	return 0;
}
