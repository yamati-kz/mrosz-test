/*
 * rclcpp 互換: CallbackGroup
 *
 * MultiThreadedExecutor で、どのコールバックを同時に動かしてよいかを決める。
 *   MutuallyExclusive: 同じグループのコールバックは、同時に 1 つだけ（ノードの既定のグループもこれ）
 *   Reentrant:         同じグループの中でも、同じコールバックでも、同時に動いてよい
 * 別のグループどうしは、いつでも同時に動いてよい。
 */
#ifndef RCLCPP_CALLBACK_GROUP_HPP_
#define RCLCPP_CALLBACK_GROUP_HPP_

#include <atomic>
#include <memory>

#include <zephyr/kernel.h>

#include "rclcpp/detail/wake.hpp"

namespace rclcpp {

enum class CallbackGroupType { MutuallyExclusive, Reentrant };

class CallbackGroup {
public:
	using SharedPtr = std::shared_ptr<CallbackGroup>;

	explicit CallbackGroup(CallbackGroupType type) : type_(type) {}

	CallbackGroup(const CallbackGroup &) = delete;
	CallbackGroup &operator=(const CallbackGroup &) = delete;

	CallbackGroupType type() const { return type_; }

	/*
	 * 以下は Node と Executor が使う。
	 * enter が false なら、ほかのスレッドが実行中。終わったときに、待っている Executor を起こす。
	 */
	bool enter()
	{
		if (type_ == CallbackGroupType::Reentrant || !busy_.exchange(true)) {
			return true;
		}
		skipped_ = true;
		/* skipped_ を立てる前に終わっていた場合に備えて、もう一度だけ試す */
		return !busy_.exchange(true);
	}

	void leave()
	{
		if (type_ == CallbackGroupType::Reentrant) {
			return;
		}
		busy_ = false;
		if (skipped_.exchange(false)) {
			k_sem_give(&detail::wake_sem());
		}
	}

	/* 今すぐ実行できるか。できないときは、終わったときに起こしてもらう */
	bool available()
	{
		if (!enter()) {
			return false;
		}
		leave();
		return true;
	}

private:
	const CallbackGroupType type_;
	std::atomic<bool> busy_{false};
	std::atomic<bool> skipped_{false};
};

} // namespace rclcpp

#endif /* RCLCPP_CALLBACK_GROUP_HPP_ */
