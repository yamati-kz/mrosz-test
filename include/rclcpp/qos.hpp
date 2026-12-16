/* rclcpp 互換: QoS (#13 B)。今は履歴の深さだけを保持し、通信には使わない */
#ifndef RCLCPP_QOS_HPP_
#define RCLCPP_QOS_HPP_

#include <cstddef>

namespace rclcpp {

class QoS {
public:
	/* create_publisher<T>("topic", 10) と書けるように暗黙変換を許す */
	QoS(std::size_t depth) : depth_(depth) {}

	std::size_t depth() const { return depth_; }

private:
	std::size_t depth_;
};

/* create_service / create_client の QoS の既定値 */
class ServicesQoS : public QoS {
public:
	ServicesQoS() : QoS(10) {}
};

} // namespace rclcpp

#endif /* RCLCPP_QOS_HPP_ */
