/*
 * link_cut: 有線 LAN のリンクをボードの側から切って戻し、通信の復帰を確かめる（tools/link_cut_test.py が使う）
 *
 * 1 秒ごとに /up へ送り、/down を受ける。その間に CONFIG_LINK_CUT_SECONDS の秒数ずつリンクを切る。
 * "PUB"、"GOT"、"CUT"、"JOIN"、"CUTS DONE" の行は、link_cut_test.py が判定に使う。
 */
#include <chrono>
#include <cstdlib>
#include <memory>
#include <string>
#include <zephyr/kernel.h>
#include <zephyr/net/net_if.h>
#include "mros_z-platform.h"
#include "rclcpp/rclcpp.hpp"
#include "std_msgs/msg/string.hpp"

#ifdef CONFIG_LINK_CUT_W5500_MONITOR
extern "C" void w5500_monitor_start(void);
extern "C" void w5500_monitor_received(void);
#else
static void w5500_monitor_start(void) {}
static void w5500_monitor_received(void) {}
#endif

K_THREAD_STACK_DEFINE(cut_stack, 2048);
static struct k_thread cut_thread;

/* ケーブルを抜くと、Ethernet のドライバがこの 2 つの関数でリンクの変化を伝える。同じ関数を呼んで、同じ処理を起こす */
static void cutter(void *, void *, void *)
{
	struct net_if *iface = net_if_get_default();
	const char *p = CONFIG_LINK_CUT_SECONDS;
	char *end;

	k_sleep(K_SECONDS(CONFIG_LINK_CUT_START_SECONDS));
	for (long s; (s = strtol(p, &end, 10)) > 0 && end != p; p = end) {
		printk("CUT %ld\n", s);
		net_if_carrier_off(iface);
		k_sleep(K_SECONDS(s));
		printk("JOIN %ld\n", s);
		net_if_carrier_on(iface);
		k_sleep(K_SECONDS(CONFIG_LINK_CUT_SETTLE_SECONDS));
	}
	printk("CUTS DONE\n");
}

int main(void)
{
	if (mros_z_platform_network_connect() != 0) {
		return -1;
	}

	rclcpp::init(0, nullptr);
	auto node = std::make_shared<rclcpp::Node>("link_cut");
	auto pub = node->create_publisher<std_msgs::msg::String>("up", 10);
	auto sub = node->create_subscription<std_msgs::msg::String>(
		"down", 10, [](const std_msgs::msg::String &msg) {
			w5500_monitor_received();
			printk("GOT %s\n", msg.data.c_str());
		});
	if (!pub || !sub) {
		printk("CREATE FAILED\n");
		return -1;
	}

	int count = 0;
	auto timer = node->create_wall_timer(std::chrono::seconds(1), [&]() {
		std_msgs::msg::String msg;
		msg.data = "up " + std::to_string(count++);
		printk("PUB %s\n", msg.data.c_str());
		pub->publish(msg);
	});

	w5500_monitor_start();
	k_thread_create(&cut_thread, cut_stack, K_THREAD_STACK_SIZEOF(cut_stack), cutter, nullptr, nullptr, nullptr,
			5, 0, K_NO_WAIT);
	rclcpp::spin(node);
	return 0;
}
