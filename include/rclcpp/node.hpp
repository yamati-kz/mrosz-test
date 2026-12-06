/* rclcpp 互換: Node (#13 B) */
#ifndef RCLCPP_NODE_HPP_
#define RCLCPP_NODE_HPP_

#include <memory>
#include <string>
#include <utility>

#include <zephyr/sys/printk.h>

#include "rclcpp/logging.hpp"
#include "rclcpp/publisher.hpp"
#include "rclcpp/qos.hpp"

namespace rclcpp {

class Node : public std::enable_shared_from_this<Node> {
public:
	using SharedPtr = std::shared_ptr<Node>;

	/*
	 * ノード名は今は CONFIG_MROS_Z_NODE_NAME で固定される。
	 * 違う名前を渡したときは、その旨を警告する（名前の指定は別 Issue で対応）。
	 */
	explicit Node(const std::string &node_name) : name_(node_name)
	{
		if (name_ != CONFIG_MROS_Z_NODE_NAME) {
			printk("[WARN] [mros_z]: node name '%s' is ignored; using '%s' "
			       "(CONFIG_MROS_Z_NODE_NAME)\n",
			       name_.c_str(), CONFIG_MROS_Z_NODE_NAME);
			name_ = CONFIG_MROS_Z_NODE_NAME;
		}
	}

	const char *get_name() const { return name_.c_str(); }

	Logger get_logger() const { return Logger(name_); }

	/* qos は今は無視する（QoS は rmw_zenoh の既定値で固定） */
	template <typename MessageT>
	typename Publisher<MessageT>::SharedPtr
	create_publisher(const std::string &topic, const QoS &qos)
	{
		(void)qos;
		return Publisher<MessageT>::create(topic);
	}

private:
	std::string name_;
};

} // namespace rclcpp

#endif /* RCLCPP_NODE_HPP_ */
