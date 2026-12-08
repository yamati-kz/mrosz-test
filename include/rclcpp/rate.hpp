/* rclcpp 互換: Rate (#30)。期限を積み上げて、一定の周期で sleep する */
#ifndef RCLCPP_RATE_HPP_
#define RCLCPP_RATE_HPP_

#include <chrono>
#include <cstdint>

#include <zephyr/kernel.h>

namespace rclcpp {

class Rate {
public:
	explicit Rate(double hz) : Rate(from_hz(hz), 0) {}
	explicit Rate(std::chrono::nanoseconds period)
		: Rate(std::chrono::duration_cast<std::chrono::milliseconds>(period).count(), 0)
	{
	}

	/* 次の期限まで待つ。すでに期限を過ぎていたら、待たずに false */
	bool sleep()
	{
		const int64_t now = k_uptime_get();
		const bool in_time = now < next_ms_;

		if (in_time) {
			k_sleep(K_MSEC(next_ms_ - now));
		}
		next_ms_ += period_ms_;
		if (!in_time && next_ms_ <= now) {
			/* 1 周期以上遅れたときは、取り戻さずに今から数え直す */
			next_ms_ = now + period_ms_;
		}
		return in_time;
	}

	void reset() { next_ms_ = k_uptime_get() + period_ms_; }

private:
	Rate(int64_t period_ms, int) : period_ms_(period_ms < 1 ? 1 : period_ms) { reset(); }

	static int64_t from_hz(double hz) { return hz > 0 ? static_cast<int64_t>(1000.0 / hz) : 0; }

	int64_t period_ms_;
	int64_t next_ms_ = 0;
};

using WallRate = Rate;

} // namespace rclcpp

#endif /* RCLCPP_RATE_HPP_ */
