/* PC 上のテスト: QoS の設定と、C の API への渡し方。実行: tests/host/run.sh */
#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "rclcpp/rclcpp.hpp"
#include "std_msgs/msg/string.hpp"

static mros_z_qos_t g_pub, g_sub;
static mros_z_raw_cb_t g_cb;
static void *g_arg;

extern "C" {
int mros_z_init(const char *) { return 0; }
void mros_z_fini(void) {}
mros_z_publisher_t *mros_z_create_publisher_qos(const char *, const char *, const char *,
						const mros_z_qos_t *qos)
{
	g_pub = *qos;
	return reinterpret_cast<mros_z_publisher_t *>(1);
}
mros_z_subscription_t *mros_z_create_subscription_qos(const char *, const char *, const char *,
						      const mros_z_qos_t *qos, mros_z_raw_cb_t cb,
						      void *arg)
{
	g_sub = *qos;
	g_cb = cb;
	g_arg = arg;
	return reinterpret_cast<mros_z_subscription_t *>(1);
}
int mros_z_publish_raw(mros_z_publisher_t *, const uint8_t *, size_t) { return 0; }
}

static bool is(const mros_z_qos_t &q, mros_z_reliability_t r, mros_z_durability_t d,
	       mros_z_history_t h, size_t depth)
{
	return q.reliability == r && q.durability == d && q.history == h && q.depth == depth;
}

int main()
{
	using String = std_msgs::msg::String;

	rclcpp::init(0, nullptr);
	auto node = std::make_shared<rclcpp::Node>("mros_z_node");

	/* 数だけ: ROS 2 の既定（reliable、volatile、keep last） */
	node->create_publisher<String>("t", 7);
	assert(is(g_pub, MROS_Z_RELIABLE, MROS_Z_VOLATILE, MROS_Z_KEEP_LAST, 7));

	node->create_publisher<String>("t", rclcpp::QoS(rclcpp::KeepLast(1)).transient_local());
	assert(is(g_pub, MROS_Z_RELIABLE, MROS_Z_TRANSIENT_LOCAL, MROS_Z_KEEP_LAST, 1));

	node->create_publisher<String>("t", rclcpp::QoS(3).best_effort().transient_local().reliable()
						    .durability_volatile());
	assert(is(g_pub, MROS_Z_RELIABLE, MROS_Z_VOLATILE, MROS_Z_KEEP_LAST, 3));

	node->create_publisher<String>("t", rclcpp::QoS(3).keep_all());
	assert(is(g_pub, MROS_Z_RELIABLE, MROS_Z_VOLATILE, MROS_Z_KEEP_ALL, 64));

	/* depth 0 は 1 にする */
	assert(rclcpp::QoS(0).depth() == 1);

	const rclcpp::QoS sensor = rclcpp::SensorDataQoS();

	assert(sensor.reliability() == rclcpp::ReliabilityPolicy::BestEffort);
	assert(sensor.durability() == rclcpp::DurabilityPolicy::Volatile);
	assert(sensor.history() == rclcpp::HistoryPolicy::KeepLast && sensor.depth() == 5);

	/* Subscription: 受信キューは depth まで。超えたら古いものから捨てる */
	std::vector<std::string> got;
	auto sub = node->create_subscription<String>(
		"t", rclcpp::QoS(2).best_effort(), [&](const String &m) { got.push_back(m.data); });

	assert(is(g_sub, MROS_Z_BEST_EFFORT, MROS_Z_VOLATILE, MROS_Z_KEEP_LAST, 2));
	for (char c = 'a'; c <= 'e'; c++) {
		const uint8_t cdr[] = {0, 1, 0, 0, 2, 0, 0, 0, static_cast<uint8_t>(c), 0};

		g_cb(cdr, sizeof(cdr), g_arg);
	}
	rclcpp::spin_some(node);
	assert((got == std::vector<std::string>{"d", "e"}));

	std::puts("TEST_QOS_OK");
	return 0;
}
