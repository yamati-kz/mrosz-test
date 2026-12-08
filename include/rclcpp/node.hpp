/* rclcpp 互換: Node (#13 B) */
#ifndef RCLCPP_NODE_HPP_
#define RCLCPP_NODE_HPP_

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#include "rclcpp/client.hpp"
#include "rclcpp/logging.hpp"
#include "rclcpp/publisher.hpp"
#include "rclcpp/qos.hpp"
#include "rclcpp/service.hpp"
#include "rclcpp/subscription.hpp"
#include "rclcpp/timer.hpp"

namespace rclcpp {

/* rclcpp::NodeOptions との互換のために置く（今は設定項目なし） */
class NodeOptions {};

class Node : public std::enable_shared_from_this<Node> {
public:
	using SharedPtr = std::shared_ptr<Node>;

	/*
	 * ノード名は今は CONFIG_MROS_Z_NODE_NAME で固定される。
	 * 違う名前を渡したときは、その旨を警告する（名前の指定は別 Issue で対応）。
	 */
	explicit Node(const std::string &node_name, const NodeOptions &options = NodeOptions())
		: name_(node_name)
	{
		(void)options;
		if (name_ != CONFIG_MROS_Z_NODE_NAME) {
			printk("[WARN] [mros_z]: node name '%s' is ignored; using '%s' "
			       "(CONFIG_MROS_Z_NODE_NAME)\n",
			       name_.c_str(), CONFIG_MROS_Z_NODE_NAME);
			name_ = CONFIG_MROS_Z_NODE_NAME;
		}
	}

	/* rclcpp::Node::make_shared("name") と書けるようにする（ROS 2 のチュートリアルと同じ） */
	static SharedPtr make_shared(const std::string &node_name)
	{
		return std::make_shared<Node>(node_name);
	}

	const char *get_name() const { return name_.c_str(); }

	/* rclcpp では別々の interface を返す。mros-z では、どれもノード自身 */
	Node *get_node_base_interface() { return this; }
	Node *get_node_clock_interface() { return this; }
	Node *get_node_logging_interface() { return this; }
	Node *get_node_waitables_interface() { return this; }

	Logger get_logger() const { return Logger(name_); }

	/* qos は今は無視する（QoS は rmw_zenoh の既定値で固定） */
	template <typename MessageT>
	typename Publisher<MessageT>::SharedPtr
	create_publisher(const std::string &topic, const QoS &qos)
	{
		(void)qos;
		return Publisher<MessageT>::create(topic);
	}

	/*
	 * callback は void(const MessageT &) か void(std::shared_ptr<const MessageT>)。
	 * 呼ばれるのは spin / spin_some の中（zenoh のスレッドではない）。
	 * qos.depth() を受信キューの深さに使う。
	 */
	template <typename MessageT, typename CallbackT>
	typename Subscription<MessageT>::SharedPtr
	create_subscription(const std::string &topic, const QoS &qos, CallbackT &&callback)
	{
		auto sub = Subscription<MessageT>::create(
			topic, qos.depth(),
			detail::wrap_callback<MessageT>(std::forward<CallbackT>(callback)));

		if (sub) {
			subscriptions_.push_back(sub);
		}
		return sub;
	}

	/*
	 * callback は void(const std::shared_ptr<Request>, std::shared_ptr<Response>) の形
	 * （ROS 2 のチュートリアルと同じ）。呼ばれるのは spin / spin_some の中。
	 * response に値を入れて戻ると、そのまま返信される。QoS は rmw_zenoh の既定値で固定。
	 */
	template <typename ServiceT, typename CallbackT>
	typename Service<ServiceT>::SharedPtr create_service(const std::string &service_name,
							     CallbackT &&callback)
	{
		using Req = typename Service<ServiceT>::Request;
		using Res = typename Service<ServiceT>::Response;

		static_assert(std::is_invocable_v<CallbackT &, const std::shared_ptr<Req>,
						  std::shared_ptr<Res>>,
			      "mros-z: コールバックは void(const std::shared_ptr<Request>, "
			      "std::shared_ptr<Response>) の形にしてください");

		auto svc = Service<ServiceT>::create(service_name, std::forward<CallbackT>(callback));

		if (svc) {
			services_.push_back(svc);
		}
		return svc;
	}

	/* Service を呼び出す Client。使い方は rclcpp/client.hpp を参照 */
	template <typename ServiceT>
	typename Client<ServiceT>::SharedPtr create_client(const std::string &service_name)
	{
		auto client = Client<ServiceT>::create(service_name);

		if (client) {
			add_waitable(client);
		}
		return client;
	}

	/*
	 * 周期 period で callback（引数なし）を呼ぶタイマを作る。呼ばれるのは spin / spin_some の中。
	 * 例: create_wall_timer(500ms, std::bind(&MinimalPublisher::timer_callback, this))
	 */
	template <typename DurationRepT, typename DurationT, typename CallbackT>
	TimerBase::SharedPtr create_wall_timer(std::chrono::duration<DurationRepT, DurationT> period,
					       CallbackT callback)
	{
		auto period_ms =
			std::chrono::duration_cast<std::chrono::milliseconds>(period).count();
		auto timer = std::make_shared<TimerBase>(static_cast<int64_t>(period_ms),
							 k_uptime_get(),
							 std::function<void()>(std::move(callback)));

		timers_.push_back(timer);
		return timer;
	}

	/* spin で execute_pending() を呼ぶ対象を足す（rclcpp_action の Server が使う、#17） */
	void add_waitable(std::shared_ptr<ServiceBase> waitable)
	{
		services_.push_back(std::move(waitable));
	}

	/* 溜まっているメッセージと、期限の来たタイマのコールバックを呼ぶ（spin_some の本体） */
	void execute_pending()
	{
		for (auto &sub : subscriptions_) {
			sub->execute_pending();
		}
		for (auto &svc : services_) {
			svc->execute_pending();
		}

		int64_t now = k_uptime_get();

		for (auto &timer : timers_) {
			timer->execute_if_due(now);
		}
	}

	/* 次のタイマの期限までの ms。max_ms が上限（タイマがなければ max_ms） */
	int64_t wait_time_ms(int64_t max_ms) const
	{
		int64_t now = k_uptime_get();
		int64_t wait = max_ms;

		for (const auto &timer : timers_) {
			int64_t t = timer->time_until_next_ms(now);

			if (t >= 0 && t < wait) {
				wait = t;
			}
		}
		return wait;
	}

private:
	std::string name_;
	std::vector<std::shared_ptr<SubscriptionBase>> subscriptions_;
	std::vector<std::shared_ptr<ServiceBase>> services_;
	std::vector<TimerBase::SharedPtr> timers_;
};

} // namespace rclcpp

#endif /* RCLCPP_NODE_HPP_ */
