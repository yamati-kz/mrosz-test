/* rclcpp 互換: Node (#13 B) */
#ifndef RCLCPP_NODE_HPP_
#define RCLCPP_NODE_HPP_

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#include "rclcpp/detail/node_parameters.hpp"
#include "rclcpp/callback_group.hpp"
#include "rclcpp/client.hpp"
#include "rclcpp/logging.hpp"
#include "rclcpp/parameter.hpp"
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

	/*
	 * MultiThreadedExecutor で同時に動かしてよい範囲を決めるグループを作る。
	 * create_subscription / create_wall_timer などに渡す。渡さなければ、ノードの既定のグループに入る。
	 */
	CallbackGroup::SharedPtr create_callback_group(CallbackGroupType type)
	{
		return std::make_shared<CallbackGroup>(type);
	}

	const char *get_name() const { return name_.c_str(); }

	/* rclcpp では別々の interface を返す。mros-z では、どれもノード自身 */
	Node *get_node_base_interface() { return this; }
	Node *get_node_clock_interface() { return this; }
	Node *get_node_logging_interface() { return this; }
	Node *get_node_waitables_interface() { return this; }

	Logger get_logger() const { return Logger(name_); }

	/* QoS は rclcpp/qos.hpp を参照。対応していない QoS なら、失敗して nullptr を返す */
	template <typename MessageT>
	typename Publisher<MessageT>::SharedPtr
	create_publisher(const std::string &topic, const QoS &qos)
	{
		return Publisher<MessageT>::create(topic, qos);
	}

	/*
	 * callback は void(const MessageT &) か void(std::shared_ptr<const MessageT>)。
	 * 呼ばれるのは spin / spin_some の中（zenoh のスレッドではない）。
	 * qos.depth() を受信キューの深さに使う。
	 */
	template <typename MessageT, typename CallbackT>
	typename Subscription<MessageT>::SharedPtr
	create_subscription(const std::string &topic, const QoS &qos, CallbackT &&callback,
			    const SubscriptionOptions &options = SubscriptionOptions())
	{
		auto sub = Subscription<MessageT>::create(
			topic, qos,
			detail::wrap_callback<MessageT>(std::forward<CallbackT>(callback)));

		if (sub) {
			subscriptions_.push_back({sub, group_or_default(options.callback_group)});
		}
		return sub;
	}

	/*
	 * callback は void(const std::shared_ptr<Request>, std::shared_ptr<Response>) の形
	 * （ROS 2 のチュートリアルと同じ）。呼ばれるのは spin / spin_some の中。
	 * response に値を入れて戻ると、そのまま返信される。QoS は rmw_zenoh の既定値で固定。
	 */
	template <typename ServiceT, typename CallbackT>
	typename Service<ServiceT>::SharedPtr
	create_service(const std::string &service_name, CallbackT &&callback,
		       const QoS &qos = ServicesQoS(), CallbackGroup::SharedPtr group = nullptr)
	{
		(void)qos;

		using Req = typename Service<ServiceT>::Request;
		using Res = typename Service<ServiceT>::Response;

		static_assert(std::is_invocable_v<CallbackT &, const std::shared_ptr<Req>,
						  std::shared_ptr<Res>>,
			      "mros-z: コールバックは void(const std::shared_ptr<Request>, "
			      "std::shared_ptr<Response>) の形にしてください");

		auto svc = Service<ServiceT>::create(service_name, std::forward<CallbackT>(callback));

		if (svc) {
			add_waitable(svc, std::move(group));
		}
		return svc;
	}

	/* Service を呼び出す Client。使い方は rclcpp/client.hpp を参照 */
	template <typename ServiceT>
	typename Client<ServiceT>::SharedPtr
	create_client(const std::string &service_name, const QoS &qos = ServicesQoS(),
		      CallbackGroup::SharedPtr group = nullptr)
	{
		(void)qos;

		auto client = Client<ServiceT>::create(service_name);

		if (client) {
			add_waitable(client, std::move(group));
		}
		return client;
	}

	/*
	 * パラメータ (#18)。最初に使ったときに、Parameter Services（`ros2 param ...` 用）と
	 * /parameter_events を作る。例外は使わないので、失敗は戻り値と警告で知らせる。
	 */

	/*
	 * 宣言して、値を返す。すでに宣言済みなら警告して、今の値を返す。
	 * 例: auto name = declare_parameter<std::string>("my_parameter", "world");
	 */
	template <typename ParameterT>
	ParameterT declare_parameter(const std::string &name, const ParameterT &default_value,
				     const rcl_interfaces::msg::ParameterDescriptor &descriptor =
					     rcl_interfaces::msg::ParameterDescriptor())
	{
		ParameterValue value;

		parameters().declare(name, ParameterValue(default_value), descriptor, &value);
		return detail::value_as<ParameterT>(value);
	}

	ParameterValue declare_parameter(const std::string &name, const ParameterValue &default_value,
					 const rcl_interfaces::msg::ParameterDescriptor &descriptor =
						 rcl_interfaces::msg::ParameterDescriptor())
	{
		ParameterValue value;

		parameters().declare(name, default_value, descriptor, &value);
		return value;
	}

	bool has_parameter(const std::string &name) { return parameters().has(name); }

	void undeclare_parameter(const std::string &name)
	{
		if (!parameters().undeclare(name)) {
			printk("[WARN] [mros_z]: parameter '%s' cannot be undeclared\n", name.c_str());
		}
	}

	/* 未宣言なら、値のない Parameter（get_type() が PARAMETER_NOT_SET）を返す */
	Parameter get_parameter(const std::string &name) { return parameters().get(name); }

	/* 宣言済みで、型が合えば true（parameter に値を入れる） */
	template <typename ParameterT>
	bool get_parameter(const std::string &name, ParameterT &parameter)
	{
		Parameter p = parameters().get(name);

		if (p.get_type() == ParameterValue(ParameterT()).get_type()) {
			parameter = detail::value_as<ParameterT>(p.get_parameter_value());
			return true;
		}
		return false;
	}

	/* 取れなければ alternative_value を入れる。取れたら true */
	template <typename ParameterT>
	bool get_parameter_or(const std::string &name, ParameterT &parameter,
			      const ParameterT &alternative_value)
	{
		if (get_parameter(name, parameter)) {
			return true;
		}
		parameter = alternative_value;
		return false;
	}

	rcl_interfaces::msg::SetParametersResult set_parameter(const Parameter &parameter)
	{
		return parameters().set_one(parameter);
	}

	std::vector<rcl_interfaces::msg::SetParametersResult>
	set_parameters(const std::vector<Parameter> &parameters_to_set)
	{
		std::vector<rcl_interfaces::msg::SetParametersResult> results;

		for (const auto &p : parameters_to_set) {
			results.push_back(parameters().set_one(p));
		}
		return results;
	}

	rcl_interfaces::msg::SetParametersResult
	set_parameters_atomically(const std::vector<Parameter> &parameters_to_set)
	{
		return parameters().set_atomically(parameters_to_set);
	}

	rcl_interfaces::msg::ParameterDescriptor describe_parameter(const std::string &name)
	{
		rcl_interfaces::msg::ParameterDescriptor d;

		parameters().describe(name, &d);
		return d;
	}

	rcl_interfaces::msg::ListParametersResult
	list_parameters(const std::vector<std::string> &prefixes, uint64_t depth)
	{
		return parameters().list(prefixes, depth);
	}

	/*
	 * パラメータを変更する前に呼ばれる。戻り値の successful が false なら、変更は拒否される。
	 * 戻り値の shared_ptr を持っている間だけ有効。
	 */
	template <typename CallbackT>
	std::shared_ptr<OnSetParametersCallbackHandle> add_on_set_parameters_callback(CallbackT callback)
	{
		auto handle = std::make_shared<OnSetParametersCallbackHandle>();

		handle->callback = std::move(callback);
		parameters().add_callback(handle);
		return handle;
	}

	void remove_on_set_parameters_callback(const OnSetParametersCallbackHandle *handle)
	{
		parameters().remove_callback(handle);
	}

	/*
	 * 周期 period で callback（引数なし）を呼ぶタイマを作る。呼ばれるのは spin / spin_some の中。
	 * 例: create_wall_timer(500ms, std::bind(&MinimalPublisher::timer_callback, this))
	 */
	template <typename DurationRepT, typename DurationT, typename CallbackT>
	TimerBase::SharedPtr create_wall_timer(std::chrono::duration<DurationRepT, DurationT> period,
					       CallbackT callback,
					       CallbackGroup::SharedPtr group = nullptr)
	{
		auto period_ms =
			std::chrono::duration_cast<std::chrono::milliseconds>(period).count();
		auto timer = std::make_shared<TimerBase>(static_cast<int64_t>(period_ms),
							 k_uptime_get(),
							 std::function<void()>(std::move(callback)));

		timers_.push_back({timer, group_or_default(std::move(group))});
		return timer;
	}

	/* spin で execute_pending() を呼ぶ対象を足す（rclcpp_action の Server が使う、#17） */
	void add_waitable(std::shared_ptr<ServiceBase> waitable,
			  CallbackGroup::SharedPtr group = nullptr)
	{
		services_.push_back({std::move(waitable), group_or_default(std::move(group))});
	}

	/*
	 * 溜まっているメッセージと、期限の来たタイマのコールバックを呼ぶ（spin_some の本体）。
	 * 複数のスレッドから同時に呼んでよい。ほかのスレッドが実行中の MutuallyExclusive の
	 * グループは飛ばす（終わったときに Executor が起こされて、もう一度ここに来る）。
	 * コールバックの中で create_* されても壊れないように、添字で回して、要素をコピーして使う。
	 */
	void execute_pending()
	{
		for (std::size_t i = 0; i < subscriptions_.size(); i++) {
			auto entry = subscriptions_[i];

			if (entry.group->enter()) {
				entry.item->execute_pending();
				entry.group->leave();
			}
		}
		for (std::size_t i = 0; i < services_.size(); i++) {
			auto entry = services_[i];

			if (entry.group->enter()) {
				entry.item->execute_pending();
				entry.group->leave();
			}
		}
		if (parameters_ && default_group_->enter()) {
			parameters_->execute_pending();
			default_group_->leave();
		}
		for (std::size_t i = 0; i < timers_.size(); i++) {
			auto entry = timers_[i];

			if (entry.group->enter()) {
				entry.item->execute_if_due(k_uptime_get());
				entry.group->leave();
			}
		}
	}

	/*
	 * 次のタイマの期限までの ms。max_ms が上限（タイマがなければ max_ms）。
	 * ほかのスレッドが実行中のグループのタイマは数えない（期限が過ぎていても実行できず、
	 * 待ち時間 0 で空回りするため。グループが空いたときに起こされる）。
	 */
	int64_t wait_time_ms(int64_t max_ms) const
	{
		int64_t now = k_uptime_get();
		int64_t wait = max_ms;

		for (std::size_t i = 0; i < timers_.size(); i++) {
			const auto entry = timers_[i];
			int64_t t = entry.item->time_until_next_ms(now);

			if (t >= 0 && t < wait && entry.group->available()) {
				wait = t;
			}
		}
		return wait;
	}

private:
	/* コールバックを持つものと、その CallbackGroup */
	template <typename T>
	struct Entry {
		std::shared_ptr<T> item;
		CallbackGroup::SharedPtr group;
	};

	CallbackGroup::SharedPtr group_or_default(CallbackGroup::SharedPtr group) const
	{
		return group ? std::move(group) : default_group_;
	}

	/* 最初に使ったときに作る */
	detail::NodeParameters &parameters()
	{
		if (!parameters_) {
			auto p = std::make_shared<detail::NodeParameters>(name_);

			p->start();
			parameters_ = p;
			parameters_impl_ = p.get();
		}
		return *parameters_impl_;
	}

	std::string name_;
	std::shared_ptr<detail::ParametersInterface> parameters_;
	detail::NodeParameters *parameters_impl_ = nullptr;
	CallbackGroup::SharedPtr default_group_ =
		std::make_shared<CallbackGroup>(CallbackGroupType::MutuallyExclusive);
	std::vector<Entry<SubscriptionBase>> subscriptions_;
	std::vector<Entry<ServiceBase>> services_;
	std::vector<Entry<TimerBase>> timers_;
};

} // namespace rclcpp

#endif /* RCLCPP_NODE_HPP_ */
