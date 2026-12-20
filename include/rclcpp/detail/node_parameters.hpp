/*
 * rclcpp 互換: ノードのパラメータ (#18)
 *
 * 値の保持と検証（型、read-only、範囲、on_set_parameters のコールバック）と、
 * ROS 2 から `ros2 param list / get / set / describe` で操作するための 6 つの Service
 * （get_parameters、get_parameter_types、set_parameters、set_parameters_atomically、
 * describe_parameters、list_parameters）と、/parameter_events への publish を持つ。
 *
 * Node は、最初にパラメータを使ったときに作る（使わないノードは、ROM も RAM も使わない）。
 * 例外は使わない。rclcpp が例外を投げる場面（未宣言、型の不一致など）は、警告を表示して、
 * 失敗を戻り値で返す。
 */
#ifndef RCLCPP_DETAIL_NODE_PARAMETERS_HPP_
#define RCLCPP_DETAIL_NODE_PARAMETERS_HPP_

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#include "builtin_interfaces/msg/time.hpp"
#include "rcl_interfaces/msg/list_parameters_result.hpp"
#include "rcl_interfaces/msg/parameter_descriptor.hpp"
#include "rcl_interfaces/msg/parameter_event.hpp"
#include "rcl_interfaces/msg/set_parameters_result.hpp"
#include "rcl_interfaces/srv/describe_parameters.hpp"
#include "rcl_interfaces/srv/get_parameter_types.hpp"
#include "rcl_interfaces/srv/get_parameters.hpp"
#include "rcl_interfaces/srv/list_parameters.hpp"
#include "rcl_interfaces/srv/set_parameters.hpp"
#include "rcl_interfaces/srv/set_parameters_atomically.hpp"
#include "rclcpp/parameter.hpp"
#include "rclcpp/publisher.hpp"
#include "rclcpp/service.hpp"

namespace rclcpp {

/* add_on_set_parameters_callback の戻り値。shared_ptr を手放すと、コールバックは外れる */
struct OnSetParametersCallbackHandle {
	using OnParametersSetCallbackType =
		std::function<rcl_interfaces::msg::SetParametersResult(const std::vector<Parameter> &)>;

	OnParametersSetCallbackType callback;
};

namespace detail {

class ParametersInterface {
public:
	virtual ~ParametersInterface() = default;

	/* Parameter Services の Request を処理する（Node::execute_pending から呼ばれる） */
	virtual void execute_pending() = 0;
};

class NodeParameters : public ParametersInterface {
public:
	using Descriptor = rcl_interfaces::msg::ParameterDescriptor;
	using Result = rcl_interfaces::msg::SetParametersResult;

	explicit NodeParameters(const std::string &node_name) : node_name_(node_name) {}

	/* Parameter Services と /parameter_events を作る。何度呼んでもよい。使える状態なら true */
	bool start()
	{
		if (started_) {
			return true;
		}
		/*
		 * CONFIG_MROS_Z_PUBLISHER / CONFIG_MROS_Z_SERVICE が無いときは、作らない。
		 * パラメータはアプリの中では使えるが、ROS 2 からは見えない。
		 */
#if defined(CONFIG_MROS_Z_PUBLISHER)
		event_pub_ = Publisher<rcl_interfaces::msg::ParameterEvent>::create("/parameter_events",
									 ParameterEventsQoS());
#endif

#if defined(CONFIG_MROS_Z_SERVICE)
		using namespace rcl_interfaces::srv;

		get_srv_ = Service<GetParameters>::create(
			node_name_ + "/get_parameters",
			[this](const std::shared_ptr<GetParameters::Request> q,
			       std::shared_ptr<GetParameters::Response> r) {
				for (const auto &n : q->names) {
					auto it = params_.find(n);

					r->values.push_back(it == params_.end()
								    ? rcl_interfaces::msg::ParameterValue()
								    : it->second.value.to_value_msg());
				}
			});
		types_srv_ = Service<GetParameterTypes>::create(
			node_name_ + "/get_parameter_types",
			[this](const std::shared_ptr<GetParameterTypes::Request> q,
			       std::shared_ptr<GetParameterTypes::Response> r) {
				for (const auto &n : q->names) {
					auto it = params_.find(n);

					r->types.push_back(it == params_.end()
								   ? uint8_t(0)
								   : uint8_t(it->second.value.get_type()));
				}
			});
		set_srv_ = Service<SetParameters>::create(
			node_name_ + "/set_parameters",
			[this](const std::shared_ptr<SetParameters::Request> q,
			       std::shared_ptr<SetParameters::Response> r) {
				for (const auto &p : q->parameters) {
					r->results.push_back(set_one(Parameter::from_parameter_msg(p)));
				}
			});
		atomic_srv_ = Service<SetParametersAtomically>::create(
			node_name_ + "/set_parameters_atomically",
			[this](const std::shared_ptr<SetParametersAtomically::Request> q,
			       std::shared_ptr<SetParametersAtomically::Response> r) {
				std::vector<Parameter> ps;

				for (const auto &p : q->parameters) {
					ps.push_back(Parameter::from_parameter_msg(p));
				}
				r->result = set_atomically(ps);
			});
		describe_srv_ = Service<DescribeParameters>::create(
			node_name_ + "/describe_parameters",
			[this](const std::shared_ptr<DescribeParameters::Request> q,
			       std::shared_ptr<DescribeParameters::Response> r) {
				/* rclcpp と同じく、1 つでも未宣言があれば、空を返す */
				for (const auto &n : q->names) {
					if (params_.find(n) == params_.end()) {
						r->descriptors.clear();
						return;
					}
					r->descriptors.push_back(params_.at(n).descriptor);
				}
			});
		list_srv_ = Service<ListParameters>::create(
			node_name_ + "/list_parameters",
			[this](const std::shared_ptr<ListParameters::Request> q,
			       std::shared_ptr<ListParameters::Response> r) {
				r->result = list(q->prefixes, q->depth);
			});

		started_ = get_srv_ && types_srv_ && set_srv_ && atomic_srv_ && describe_srv_ &&
			   list_srv_;
		if (!started_) {
			printk("[WARN] [mros_z]: could not create all parameter services "
			       "(CONFIG_MROS_Z_MAX_SERVICES / CONFIG_MROS_Z_MAX_PUBLISHERS)\n");
		}
#else
		printk("[WARN] [mros_z]: parameters are not visible from ROS 2 "
		       "(CONFIG_MROS_Z_SERVICE=n)\n");
		started_ = true;
#endif
		return started_;
	}

	void execute_pending() override
	{
		for (ServiceBase *s : {static_cast<ServiceBase *>(get_srv_.get()),
				       static_cast<ServiceBase *>(types_srv_.get()),
				       static_cast<ServiceBase *>(set_srv_.get()),
				       static_cast<ServiceBase *>(atomic_srv_.get()),
				       static_cast<ServiceBase *>(describe_srv_.get()),
				       static_cast<ServiceBase *>(list_srv_.get())}) {
			if (s != nullptr) {
				s->execute_pending();
			}
		}
	}

	/* 宣言する。宣言できたら true を返し、*out に値を入れる。すでに宣言済みなら、今の値を返す */
	bool declare(const std::string &name, const ParameterValue &value, const Descriptor &descriptor,
		     ParameterValue *out)
	{
		auto it = params_.find(name);

		if (it != params_.end()) {
			printk("[WARN] [mros_z]: parameter '%s' has already been declared\n",
			       name.c_str());
			*out = it->second.value;
			return false;
		}

		Entry entry;

		entry.value = value;
		entry.descriptor = descriptor;
		entry.descriptor.name = name;
		if (entry.descriptor.type == 0) {
			entry.descriptor.type = uint8_t(value.get_type());
		}

		Result r = check_range(entry.descriptor, name, value);

		if (r.successful) {
			r = run_callbacks({Parameter(name, value)});
		}
		if (!r.successful) {
			printk("[WARN] [mros_z]: parameter '%s' was not declared: %s\n", name.c_str(),
			       r.reason.c_str());
			*out = value;
			return false;
		}

		params_.emplace(name, std::move(entry));
		publish_event({Parameter(name, value)}, {}, {});
		*out = value;
		return true;
	}

	bool undeclare(const std::string &name)
	{
		auto it = params_.find(name);

		if (it == params_.end() || it->second.descriptor.read_only) {
			return false;
		}
		Parameter p(name, it->second.value);

		params_.erase(it);
		publish_event({}, {}, {p});
		return true;
	}

	bool has(const std::string &name) const { return params_.find(name) != params_.end(); }

	/* 未宣言なら、値のない Parameter（PARAMETER_NOT_SET）を返す */
	Parameter get(const std::string &name) const
	{
		auto it = params_.find(name);

		return it == params_.end() ? Parameter(name, ParameterValue())
					   : Parameter(name, it->second.value);
	}

	bool describe(const std::string &name, Descriptor *out) const
	{
		auto it = params_.find(name);

		if (it == params_.end()) {
			return false;
		}
		*out = it->second.descriptor;
		return true;
	}

	/* 1 つだけ設定する（コールバックも 1 つずつ） */
	Result set_one(const Parameter &p)
	{
		Result r = check(p);

		if (r.successful) {
			r = run_callbacks({p});
		}
		if (r.successful) {
			apply(p);
			publish_event({}, {p}, {});
		}
		return r;
	}

	/* 全部が通るときだけ、全部を設定する（コールバックは 1 回） */
	Result set_atomically(const std::vector<Parameter> &ps)
	{
		Result r;

		r.successful = true;
		for (const auto &p : ps) {
			r = check(p);
			if (!r.successful) {
				return r;
			}
		}
		r = run_callbacks(ps);
		if (!r.successful) {
			return r;
		}
		for (const auto &p : ps) {
			apply(p);
		}
		publish_event({}, ps, {});
		return r;
	}

	rcl_interfaces::msg::ListParametersResult list(const std::vector<std::string> &prefixes,
						       uint64_t depth) const
	{
		rcl_interfaces::msg::ListParametersResult result;
		const uint64_t recursive = rcl_interfaces::srv::ListParameters::Request::DEPTH_RECURSIVE;

		for (const auto &kv : params_) {
			const std::string &name = kv.first;
			const uint64_t name_depth = uint64_t(std::count(name.begin(), name.end(), '.')) + 1;
			bool listed = false;

			if (prefixes.empty()) {
				listed = depth == recursive || name_depth <= depth;
			}
			for (const auto &prefix : prefixes) {
				if (name == prefix) {
					listed = true;
				} else if (name.size() > prefix.size() && name.compare(0, prefix.size(), prefix) == 0 &&
					   name[prefix.size()] == '.') {
					const uint64_t prefix_depth =
						uint64_t(std::count(prefix.begin(), prefix.end(), '.')) + 1;

					listed = listed || depth == recursive ||
						 name_depth - prefix_depth <= depth;
				}
			}
			if (!listed) {
				continue;
			}
			result.names.push_back(name);

			const auto dot = name.rfind('.');

			if (dot != std::string::npos) {
				const std::string prefix = name.substr(0, dot);

				if (std::find(result.prefixes.begin(), result.prefixes.end(), prefix) ==
				    result.prefixes.end()) {
					result.prefixes.push_back(prefix);
				}
			}
		}
		return result;
	}

	void add_callback(const std::shared_ptr<OnSetParametersCallbackHandle> &handle)
	{
		callbacks_.push_back(handle);
	}

	void remove_callback(const OnSetParametersCallbackHandle *handle)
	{
		callbacks_.erase(std::remove_if(callbacks_.begin(), callbacks_.end(),
						[handle](const std::weak_ptr<OnSetParametersCallbackHandle> &w) {
							auto s = w.lock();

							return !s || s.get() == handle;
						}),
				 callbacks_.end());
	}

private:
	struct Entry {
		ParameterValue value;
		Descriptor descriptor;
	};

	static Result fail(std::string reason)
	{
		Result r;

		r.successful = false;
		r.reason = std::move(reason);
		return r;
	}

	static Result ok()
	{
		Result r;

		r.successful = true;
		return r;
	}

	static Result check_range(const Descriptor &d, const std::string &name, const ParameterValue &v)
	{
		if (v.get_type() == ParameterType::PARAMETER_INTEGER && !d.integer_range.empty()) {
			const auto &range = d.integer_range[0];
			const int64_t x = v.get<int64_t>();

			if (x < range.from_value || x > range.to_value) {
				return fail("Parameter " + name + " doesn't comply with integer range.");
			}
			if (range.step != 0 && x != range.from_value && x != range.to_value &&
			    uint64_t(x - range.from_value) % range.step != 0) {
				return fail("The parameter value for " + name +
					    " is not a multiple of the step.");
			}
		}
		if (v.get_type() == ParameterType::PARAMETER_DOUBLE && !d.floating_point_range.empty()) {
			const auto &range = d.floating_point_range[0];
			const double x = v.get<double>();

			if (x < range.from_value || x > range.to_value) {
				return fail("Parameter " + name + " doesn't comply with floating point range.");
			}
			if (range.step != 0.0 && x != range.from_value && x != range.to_value) {
				const double steps = (x - range.from_value) / range.step;

				if (std::fabs(steps - std::round(steps)) > 1e-6) {
					return fail("The parameter value for " + name +
						    " is not a multiple of the step.");
				}
			}
		}
		return ok();
	}

	/* 設定してよいかの確認（宣言済み、read-only、型、範囲）。値はまだ変えない */
	Result check(const Parameter &p) const
	{
		auto it = params_.find(p.get_name());

		if (it == params_.end()) {
			return fail("Parameter " + p.get_name() + " cannot be set because it was not declared");
		}

		const Entry &e = it->second;

		if (e.descriptor.read_only) {
			return fail("Parameter " + p.get_name() + " cannot be set because it is read-only");
		}
		if (p.get_type() == ParameterType::PARAMETER_NOT_SET) {
			return e.descriptor.dynamic_typing
				       ? ok()
				       : fail("Parameter " + p.get_name() +
					      " cannot be unset because it has a static type");
		}
		if (!e.descriptor.dynamic_typing && p.get_type() != e.value.get_type()) {
			return fail(std::string("Wrong parameter type, parameter {") + p.get_name() +
				    "} is of type {" + to_string(e.value.get_type()) +
				    "}, setting it to type {" + to_string(p.get_type()) + "} is not allowed.");
		}
		return check_range(e.descriptor, p.get_name(), p.get_parameter_value());
	}

	void apply(const Parameter &p)
	{
		auto it = params_.find(p.get_name());

		if (it == params_.end()) {
			return;
		}
		if (p.get_type() == ParameterType::PARAMETER_NOT_SET) {
			params_.erase(it);
			return;
		}
		it->second.value = p.get_parameter_value();
	}

	Result run_callbacks(const std::vector<Parameter> &ps)
	{
		Result result = ok();

		for (const auto &w : callbacks_) {
			auto handle = w.lock();

			if (!handle || !handle->callback) {
				continue;
			}
			result = handle->callback(ps);
			if (!result.successful) {
				break;
			}
		}
		return result;
	}

	void publish_event(const std::vector<Parameter> &added, const std::vector<Parameter> &changed,
			   const std::vector<Parameter> &deleted)
	{
		if (!event_pub_) {
			return;
		}

		rcl_interfaces::msg::ParameterEvent ev;
		const int64_t ms = k_uptime_get();

		ev.stamp.sec = int32_t(ms / 1000);
		ev.stamp.nanosec = uint32_t((ms % 1000) * 1000000);
		ev.node = "/" + node_name_;
		for (const auto &p : added) {
			ev.new_parameters.push_back(p.to_parameter_msg());
		}
		for (const auto &p : changed) {
			ev.changed_parameters.push_back(p.to_parameter_msg());
		}
		for (const auto &p : deleted) {
			ev.deleted_parameters.push_back(p.to_parameter_msg());
		}
		event_pub_->publish(ev);
	}

	std::string node_name_;
	bool started_ = false;
	std::map<std::string, Entry> params_;
	std::vector<std::weak_ptr<OnSetParametersCallbackHandle>> callbacks_;

	Publisher<rcl_interfaces::msg::ParameterEvent>::SharedPtr event_pub_;
	Service<rcl_interfaces::srv::GetParameters>::SharedPtr get_srv_;
	Service<rcl_interfaces::srv::GetParameterTypes>::SharedPtr types_srv_;
	Service<rcl_interfaces::srv::SetParameters>::SharedPtr set_srv_;
	Service<rcl_interfaces::srv::SetParametersAtomically>::SharedPtr atomic_srv_;
	Service<rcl_interfaces::srv::DescribeParameters>::SharedPtr describe_srv_;
	Service<rcl_interfaces::srv::ListParameters>::SharedPtr list_srv_;
};

} // namespace detail
} // namespace rclcpp

#endif /* RCLCPP_DETAIL_NODE_PARAMETERS_HPP_ */
