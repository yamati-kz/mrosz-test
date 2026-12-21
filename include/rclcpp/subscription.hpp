/*
 * rclcpp 互換: Subscription<MessageT> (#13 C)
 *
 * zenoh の受信スレッドからはコールバックを直接呼ばない。
 * 受信したメッセージはキューに積み、spin / spin_some がユーザのスレッドで取り出して呼ぶ。
 * キューが QoS の深さ（depth）を超えたら、古いものから捨てる。
 */
#ifndef RCLCPP_SUBSCRIPTION_HPP_
#define RCLCPP_SUBSCRIPTION_HPP_

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>

#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#include "rclcpp/callback_group.hpp"
#include "rclcpp/detail/message_traits.hpp"
#include "rclcpp/detail/wake.hpp"
#include "rclcpp/qos.hpp"
#include "mros_z/features.hpp"

namespace rclcpp {

/* create_subscription の 4 つ目の引数。今は callback_group だけ */
struct SubscriptionOptions {
	CallbackGroup::SharedPtr callback_group;
};

class SubscriptionBase {
public:
	virtual ~SubscriptionBase() = default;

	/* 溜まっているメッセージを全部取り出して、コールバックを呼ぶ */
	virtual void execute_pending() = 0;
};

namespace detail {

/*
 * 次のどちらの形のコールバックも受け付ける（rclcpp と同じ）
 *   void f(const MessageT &)
 *   void f(std::shared_ptr<const MessageT>)
 */
template <typename MessageT, typename CallbackT>
std::function<void(const std::shared_ptr<MessageT> &)> wrap_callback(CallbackT callback)
{
	if constexpr (std::is_invocable_v<CallbackT &, const MessageT &>) {
		return [callback](const std::shared_ptr<MessageT> &msg) mutable { callback(*msg); };
	} else if constexpr (std::is_invocable_v<CallbackT &, std::shared_ptr<const MessageT>>) {
		return [callback](const std::shared_ptr<MessageT> &msg) mutable {
			callback(std::shared_ptr<const MessageT>(msg));
		};
	} else {
		static_assert(always_false<CallbackT>::value,
			      "mros-z: コールバックは void(const MessageT &) か "
			      "void(std::shared_ptr<const MessageT>) の形にしてください");
	}
}

} // namespace detail

template <typename MessageT>
class Subscription : public SubscriptionBase {
public:
	using SharedPtr = std::shared_ptr<Subscription<MessageT>>;
	using Traits = detail::MessageTraits<MessageT>;
	using Callback = std::function<void(const std::shared_ptr<MessageT> &)>;

	/* 失敗時は nullptr（例外は使わない） */
	static SharedPtr create(const std::string &topic, const QoS &qos, Callback callback)
	{
		static_assert(mros_z::feature::enabled<MessageT>(mros_z::feature::subscription),
			      "mros-z: CONFIG_MROS_Z_SUBSCRIPTION=y が必要です（prj.conf）");
		SharedPtr sub(new Subscription<MessageT>(qos.depth(), std::move(callback)));
		void *handle = Traits::create_subscription(topic.c_str(), qos.raw(), &on_raw,
							   sub.get());

		if (handle == nullptr) {
			return nullptr;
		}
		sub->handle_ = handle;
		return sub;
	}

	Subscription(const Subscription &) = delete;
	Subscription &operator=(const Subscription &) = delete;

	void execute_pending() override
	{
		for (;;) {
			std::shared_ptr<MessageT> msg;

			k_mutex_lock(&mutex_, K_FOREVER);
			if (!queue_.empty()) {
				msg = std::move(queue_.front());
				queue_.pop_front();
			}
			k_mutex_unlock(&mutex_);

			if (!msg) {
				return;
			}
			callback_(msg);
		}
	}

private:
	Subscription(std::size_t depth, Callback callback)
		: depth_(depth == 0 ? 1 : depth), callback_(std::move(callback))
	{
		k_mutex_init(&mutex_);
	}

	/* zenoh の受信スレッドから呼ばれる。ここではキューに積むだけ */
	static void on_raw(const uint8_t *data, size_t len, void *arg)
	{
		auto *self = static_cast<Subscription<MessageT> *>(arg);
		auto msg = Traits::from_raw(data, len);

		if (!msg) {
			printk("[WARN] [mros_z]: dropped a message that could not be decoded\n");
			return;
		}

		k_mutex_lock(&self->mutex_, K_FOREVER);
		if (self->queue_.size() >= self->depth_) {
			self->queue_.pop_front();
		}
		self->queue_.push_back(std::move(msg));
		k_mutex_unlock(&self->mutex_);

		k_sem_give(&detail::wake_sem());
	}

	void *handle_ = nullptr;
	std::size_t depth_;
	Callback callback_;
	struct k_mutex mutex_;
	std::deque<std::shared_ptr<MessageT>> queue_;
};

} // namespace rclcpp

#endif /* RCLCPP_SUBSCRIPTION_HPP_ */
