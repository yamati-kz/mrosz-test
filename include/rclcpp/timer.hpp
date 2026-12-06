/*
 * rclcpp 互換: WallTimer (#13 D)
 *
 * 周期は「期限の積み上げ」で管理する（コールバックの実行時間や spin の待ちで、周期がずれない）。
 * 呼ばれるのは spin / spin_some の中。
 */
#ifndef RCLCPP_TIMER_HPP_
#define RCLCPP_TIMER_HPP_

#include <cstdint>
#include <functional>
#include <memory>
#include <utility>

namespace rclcpp {

class TimerBase {
public:
	using SharedPtr = std::shared_ptr<TimerBase>;

	TimerBase(int64_t period_ms, int64_t now_ms, std::function<void()> callback)
		: period_ms_(period_ms < 1 ? 1 : period_ms), next_ms_(now_ms + period_ms_),
		  callback_(std::move(callback))
	{
	}

	/* 期限が来ていればコールバックを呼ぶ。呼んだら true */
	bool execute_if_due(int64_t now_ms)
	{
		if (canceled_ || now_ms < next_ms_) {
			return false;
		}
		next_ms_ += period_ms_;
		if (next_ms_ <= now_ms) {
			/* 1 周期以上遅れたときは、取り戻さずに今から数え直す */
			next_ms_ = now_ms + period_ms_;
		}
		callback_();
		return true;
	}

	/* 次の期限までの ms（過ぎていれば 0）。キャンセル中は -1 */
	int64_t time_until_next_ms(int64_t now_ms) const
	{
		if (canceled_) {
			return -1;
		}
		return next_ms_ > now_ms ? next_ms_ - now_ms : 0;
	}

	void cancel() { canceled_ = true; }

	bool is_canceled() const { return canceled_; }

	void reset(int64_t now_ms)
	{
		canceled_ = false;
		next_ms_ = now_ms + period_ms_;
	}

private:
	int64_t period_ms_;
	int64_t next_ms_;
	bool canceled_ = false;
	std::function<void()> callback_;
};

} // namespace rclcpp

#endif /* RCLCPP_TIMER_HPP_ */
