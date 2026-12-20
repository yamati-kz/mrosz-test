/* rclcpp 互換: Publisher<MessageT> (#13 B) */
#ifndef RCLCPP_PUBLISHER_HPP_
#define RCLCPP_PUBLISHER_HPP_

#include <memory>
#include <string>

#include <zephyr/sys/printk.h>

#include "rclcpp/detail/message_traits.hpp"
#include "rclcpp/qos.hpp"
#include "mros_z/features.hpp"

namespace rclcpp {

template <typename MessageT>
class Publisher {
public:
	using SharedPtr = std::shared_ptr<Publisher<MessageT>>;
	using Traits = detail::MessageTraits<MessageT>;

	/* 失敗時は nullptr（例外は使わない） */
	static SharedPtr create(const std::string &topic, const QoS &qos)
	{
		static_assert(mros_z::feature::enabled<MessageT>(mros_z::feature::publisher),
			      "mros-z: CONFIG_MROS_Z_PUBLISHER=y が必要です（prj.conf）");
		void *handle = Traits::create_publisher(topic.c_str(), qos.raw());

		if (handle == nullptr) {
			return nullptr;
		}
		return SharedPtr(new Publisher<MessageT>(handle));
	}

	Publisher(const Publisher &) = delete;
	Publisher &operator=(const Publisher &) = delete;

	void publish(const MessageT &msg)
	{
		int ret = Traits::publish(handle_, msg);

		if (ret != 0) {
			printk("[WARN] [mros_z]: publish failed: %d\n", ret);
		}
	}

private:
	explicit Publisher(void *handle) : handle_(handle) {}

	void *handle_;
};

} // namespace rclcpp

#endif /* RCLCPP_PUBLISHER_HPP_ */
