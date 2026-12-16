/*
 * rclcpp 互換: QoS
 *
 *   rclcpp::QoS(10)                                   reliable、volatile、keep last 10（ROS 2 の既定）
 *   rclcpp::QoS(rclcpp::KeepLast(1)).transient_local() 後から参加した相手にも、最後の 1 つを渡す
 *   rclcpp::SensorDataQoS()                           best_effort、keep last 5
 *
 * 対応しているのは、history（depth）、reliability、durability。
 * deadline、lifespan、liveliness は rmw_zenoh でも通信に効かないので、用意していない（使うとコンパイルエラー）。
 * transient_local には CONFIG_MROS_Z_TRANSIENT_LOCAL=y が必要（なければ create_* が失敗する）。
 */
#ifndef RCLCPP_QOS_HPP_
#define RCLCPP_QOS_HPP_

#include <cstddef>

#include <mros_z/mros_z.h>

#ifndef CONFIG_MROS_Z_KEEP_ALL_DEPTH
#define CONFIG_MROS_Z_KEEP_ALL_DEPTH 64
#endif

namespace rclcpp {

enum class HistoryPolicy { KeepLast = MROS_Z_KEEP_LAST, KeepAll = MROS_Z_KEEP_ALL };
enum class ReliabilityPolicy { Reliable = MROS_Z_RELIABLE, BestEffort = MROS_Z_BEST_EFFORT };
enum class DurabilityPolicy { TransientLocal = MROS_Z_TRANSIENT_LOCAL, Volatile = MROS_Z_VOLATILE };

struct QoSInitialization {
	HistoryPolicy history_policy;
	std::size_t depth;
};

struct KeepLast : public QoSInitialization {
	explicit KeepLast(std::size_t depth) : QoSInitialization{HistoryPolicy::KeepLast, depth} {}
};

/* マイコンのメモリを守るため、上限がある（CONFIG_MROS_Z_KEEP_ALL_DEPTH。超えたら古いものから捨てる） */
struct KeepAll : public QoSInitialization {
	KeepAll() : QoSInitialization{HistoryPolicy::KeepAll, CONFIG_MROS_Z_KEEP_ALL_DEPTH} {}
};

class QoS {
public:
	/* create_publisher<T>("topic", 10) と書けるように暗黙変換を許す */
	QoS(std::size_t depth) : QoS(KeepLast(depth)) {}

	explicit QoS(const QoSInitialization &init) { set_history(init); }

	QoS &keep_last(std::size_t depth) { return set_history(KeepLast(depth)); }
	QoS &keep_all() { return set_history(KeepAll()); }

	QoS &reliability(ReliabilityPolicy policy)
	{
		qos_.reliability = static_cast<mros_z_reliability_t>(policy);
		return *this;
	}
	QoS &reliable() { return reliability(ReliabilityPolicy::Reliable); }
	QoS &best_effort() { return reliability(ReliabilityPolicy::BestEffort); }

	QoS &durability(DurabilityPolicy policy)
	{
		qos_.durability = static_cast<mros_z_durability_t>(policy);
		return *this;
	}
	QoS &durability_volatile() { return durability(DurabilityPolicy::Volatile); }
	QoS &transient_local() { return durability(DurabilityPolicy::TransientLocal); }

	HistoryPolicy history() const { return static_cast<HistoryPolicy>(qos_.history); }
	std::size_t depth() const { return qos_.depth; }
	ReliabilityPolicy reliability() const
	{
		return static_cast<ReliabilityPolicy>(qos_.reliability);
	}
	DurabilityPolicy durability() const { return static_cast<DurabilityPolicy>(qos_.durability); }

	/* C の API に渡す形 */
	const mros_z_qos_t &raw() const { return qos_; }

private:
	/* depth 0 は、rmw_zenoh では既定値の意味。ここでは 1 にする */
	QoS &set_history(const QoSInitialization &init)
	{
		qos_.history = static_cast<mros_z_history_t>(init.history_policy);
		qos_.depth = init.depth == 0 ? 1 : init.depth;
		return *this;
	}

	mros_z_qos_t qos_ = {MROS_Z_RELIABLE, MROS_Z_VOLATILE, MROS_Z_KEEP_LAST, 10};
};

class SensorDataQoS : public QoS {
public:
	explicit SensorDataQoS(const QoSInitialization &init = KeepLast(5)) : QoS(init)
	{
		best_effort();
	}
};

class SystemDefaultsQoS : public QoS {
public:
	explicit SystemDefaultsQoS(const QoSInitialization &init = KeepLast(10)) : QoS(init) {}
};

class ParameterEventsQoS : public QoS {
public:
	explicit ParameterEventsQoS(const QoSInitialization &init = KeepLast(1000)) : QoS(init) {}
};

/* create_service / create_client の QoS の既定値。Service の QoS は固定で、ほかを渡しても変わらない */
class ServicesQoS : public QoS {
public:
	explicit ServicesQoS(const QoSInitialization &init = KeepLast(10)) : QoS(init) {}
};

} // namespace rclcpp

#endif /* RCLCPP_QOS_HPP_ */
