/*
 * PC 上のテスト: パラメータ (#18)
 * rclcpp 互換の API と、Parameter Services（ros2 param の相手）の動き。実行: tests/host/run.sh
 */
#include <cassert>
#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "rclcpp/rclcpp.hpp"

/* ---- C 層の代わり ---- */
struct mros_z_request {
	int id;
};

static std::map<std::string, std::pair<mros_z_request_cb_t, void *>> g_services;
static std::map<std::string, std::string> g_service_types, g_service_hashes;
static std::vector<std::pair<int, std::vector<uint8_t>>> g_responses;
static std::vector<uint8_t> g_event; /* 最後に /parameter_events へ publish されたもの */
static int g_events = 0;
static std::string g_event_topic;

extern "C" {
int mros_z_init(const char *) { return 0; }
void mros_z_fini(void) {}
mros_z_publisher_t *mros_z_create_publisher_qos(const char *topic, const char *, const char *,
						const mros_z_qos_t *)
{
	g_event_topic = topic;
	return reinterpret_cast<mros_z_publisher_t *>(0x1);
}
int mros_z_publish_raw(mros_z_publisher_t *, const uint8_t *d, size_t n)
{
	g_event.assign(d, d + n);
	g_events++;
	return 0;
}
mros_z_service_t *mros_z_create_service_raw(const char *name, const char *t, const char *h,
					    mros_z_request_cb_t cb, void *u)
{
	g_services[name] = {cb, u};
	g_service_types[name] = t;
	g_service_hashes[name] = h;
	return reinterpret_cast<mros_z_service_t *>(0x1);
}
int mros_z_service_respond_raw(mros_z_request_t *r, const uint8_t *d, size_t n)
{
	g_responses.push_back({r->id, std::vector<uint8_t>(d, d + n)});
	return 0;
}
void mros_z_request_release(mros_z_request_t *) {}
}

using namespace rcl_interfaces;
using Bytes = std::vector<uint8_t>;

template <typename T>
static Bytes encode(const T &m)
{
	mros_z::cdr::Writer w;

	mros_z::cdr::Codec<T>::write(w, m);
	return Bytes(w.data(), w.data() + w.size());
}

/* ros2 param の代わりに、Request を送って、spin_some で処理させ、Response を取り出す */
template <typename SrvT>
static typename SrvT::Response call(const std::shared_ptr<rclcpp::Node> &node, const std::string &name,
				    const typename SrvT::Request &req)
{
	static int id = 100;
	mros_z_request handle{++id};
	Bytes cdr = encode(req);

	g_responses.clear();
	g_services.at(name).first(&handle, cdr.data(), cdr.size(), g_services.at(name).second);
	rclcpp::spin_some(node);
	assert(g_responses.size() == 1 && g_responses[0].first == id);

	typename SrvT::Response res;
	mros_z::cdr::Reader r(g_responses[0].second.data(), g_responses[0].second.size());

	assert(r.ok() && mros_z::cdr::Codec<typename SrvT::Response>::read(r, res) && r.ok());
	return res;
}

static msg::ParameterEvent last_event()
{
	msg::ParameterEvent ev;
	mros_z::cdr::Reader r(g_event.data(), g_event.size());

	assert(r.ok() && mros_z::cdr::Codec<msg::ParameterEvent>::read(r, ev) && r.ok());
	return ev;
}

int main()
{
	rclcpp::init(0, nullptr);
	auto node = std::make_shared<rclcpp::Node>("mros_z_node");

	/* パラメータを使うまでは、Service も Publisher も作らない */
	assert(g_services.empty() && g_event_topic.empty());

	/* declare / get */
	assert(node->declare_parameter<std::string>("my_parameter", "world") == "world");
	assert(g_services.size() == 6 && g_event_topic == "/parameter_events");
	assert(g_services.count("mros_z_node/get_parameters") == 1);
	assert(g_services.count("mros_z_node/list_parameters") == 1);
	assert(g_service_types["mros_z_node/set_parameters"] == "rcl_interfaces::srv::dds_::SetParameters_");
	assert(g_service_hashes["mros_z_node/set_parameters"] ==
	       mros_z::ServiceInfo<srv::SetParameters>::type_hash);
	assert(node->declare_parameter<int>("count", 3) == 3);
	assert(node->declare_parameter<double>("gain", 0.5) == 0.5);
	assert(node->declare_parameter<bool>("enabled", true) == true);
	assert(node->declare_parameter<std::vector<std::string>>("names", {"a", "b"}).size() == 2);
	assert(node->has_parameter("count") && !node->has_parameter("nothing"));
	assert(node->get_parameter("my_parameter").as_string() == "world");
	assert(node->get_parameter("nothing").get_type() == rclcpp::ParameterType::PARAMETER_NOT_SET);

	/* 宣言したときの /parameter_events（new_parameters） */
	{
		int events = g_events;
		node->declare_parameter<int>("level", 1);
		assert(g_events == events + 1);
		auto ev = last_event();
		assert(ev.node == "/mros_z_node" && ev.new_parameters.size() == 1 &&
		       ev.new_parameters[0].name == "level" &&
		       ev.new_parameters[0].value.integer_value == 1);
	}

	/* 二重宣言は、今の値を返す */
	assert(node->declare_parameter<int>("count", 99) == 3);

	/* get_parameter<T>: 型が合えば true */
	{
		int64_t n = 0;
		std::string s;
		assert(node->get_parameter("count", n) && n == 3);
		assert(!node->get_parameter("count", s));
		int i = 0;
		assert(node->get_parameter("count", i) && i == 3);
		double d = 0;
		assert(node->get_parameter_or("nothing", d, 7.5) == false && d == 7.5);
	}

	/* set（型の一致、不一致） */
	{
		auto r = node->set_parameter(rclcpp::Parameter("count", 10));
		assert(r.successful && node->get_parameter("count").as_int() == 10);
		auto ev = last_event();
		assert(ev.changed_parameters.size() == 1 && ev.changed_parameters[0].value.integer_value == 10);

		r = node->set_parameter(rclcpp::Parameter("count", "ten"));
		assert(!r.successful && node->get_parameter("count").as_int() == 10);

		r = node->set_parameter(rclcpp::Parameter("nothing", 1));
		assert(!r.successful);
	}

	/* on_set_parameters のコールバックで、変更を拒否できる */
	{
		auto handle = node->add_on_set_parameters_callback(
			[](const std::vector<rclcpp::Parameter> &ps) {
				rcl_interfaces::msg::SetParametersResult r;
				r.successful = true;
				for (const auto &p : ps) {
					if (p.get_name() == "count" && p.as_int() > 100) {
						r.successful = false;
						r.reason = "too large";
					}
				}
				return r;
			});
		assert(!node->set_parameter(rclcpp::Parameter("count", 101)).successful);
		assert(node->get_parameter("count").as_int() == 10);
		assert(node->set_parameter(rclcpp::Parameter("count", 11)).successful);
		handle.reset(); /* 手放すと、外れる */
		assert(node->set_parameter(rclcpp::Parameter("count", 101)).successful);
		node->set_parameter(rclcpp::Parameter("count", 10));
	}

	/* read-only と範囲 */
	{
		rcl_interfaces::msg::ParameterDescriptor ro;
		ro.read_only = true;
		node->declare_parameter<int>("fixed", 5, ro);
		assert(!node->set_parameter(rclcpp::Parameter("fixed", 6)).successful);

		rcl_interfaces::msg::ParameterDescriptor rng;
		rcl_interfaces::msg::IntegerRange ir;
		ir.from_value = 0;
		ir.to_value = 10;
		ir.step = 2;
		rng.integer_range.push_back(ir);
		node->declare_parameter<int>("even", 4, rng);
		assert(node->set_parameter(rclcpp::Parameter("even", 8)).successful);
		assert(!node->set_parameter(rclcpp::Parameter("even", 7)).successful);
		assert(!node->set_parameter(rclcpp::Parameter("even", 12)).successful);
		assert(node->describe_parameter("even").integer_range.size() == 1);
	}

	/* set_parameters_atomically: 1 つでも失敗したら、全部やめる */
	{
		auto r = node->set_parameters_atomically({rclcpp::Parameter("count", 20),
							  rclcpp::Parameter("gain", "bad")});
		assert(!r.successful && node->get_parameter("count").as_int() == 10);
		r = node->set_parameters_atomically({rclcpp::Parameter("count", 20),
						     rclcpp::Parameter("gain", 1.5)});
		assert(r.successful && node->get_parameter("count").as_int() == 20 &&
		       node->get_parameter("gain").as_double() == 1.5);
		node->set_parameter(rclcpp::Parameter("count", 10));
	}

	/* ---- ros2 param の相手: Parameter Services ---- */

	/* get_parameters（未宣言は NOT_SET） */
	{
		srv::GetParameters::Request q;
		q.names = {"my_parameter", "nothing", "count"};
		auto r = call<srv::GetParameters>(node, "mros_z_node/get_parameters", q);
		assert(r.values.size() == 3);
		assert(r.values[0].type == msg::ParameterType::PARAMETER_STRING &&
		       r.values[0].string_value == "world");
		assert(r.values[1].type == msg::ParameterType::PARAMETER_NOT_SET);
		assert(r.values[2].type == msg::ParameterType::PARAMETER_INTEGER &&
		       r.values[2].integer_value == 10);
	}

	/* get_parameter_types */
	{
		srv::GetParameterTypes::Request q;
		q.names = {"gain", "nothing"};
		auto r = call<srv::GetParameterTypes>(node, "mros_z_node/get_parameter_types", q);
		assert(r.types.size() == 2 && r.types[0] == msg::ParameterType::PARAMETER_DOUBLE &&
		       r.types[1] == msg::ParameterType::PARAMETER_NOT_SET);
	}

	/* set_parameters（ros2 param set） */
	{
		srv::SetParameters::Request q;
		msg::Parameter p;
		p.name = "my_parameter";
		p.value.type = msg::ParameterType::PARAMETER_STRING;
		p.value.string_value = "ROS";
		q.parameters.push_back(p);
		p.name = "count";
		p.value.type = msg::ParameterType::PARAMETER_STRING; /* 型違い */
		q.parameters.push_back(p);
		auto r = call<srv::SetParameters>(node, "mros_z_node/set_parameters", q);
		assert(r.results.size() == 2 && r.results[0].successful && !r.results[1].successful);
		assert(!r.results[1].reason.empty());
		assert(node->get_parameter("my_parameter").as_string() == "ROS");
	}

	/* set_parameters_atomically */
	{
		srv::SetParametersAtomically::Request q;
		msg::Parameter p;
		p.name = "gain";
		p.value.type = msg::ParameterType::PARAMETER_DOUBLE;
		p.value.double_value = 2.0;
		q.parameters.push_back(p);
		auto r = call<srv::SetParametersAtomically>(node, "mros_z_node/set_parameters_atomically", q);
		assert(r.result.successful && node->get_parameter("gain").as_double() == 2.0);
	}

	/* describe_parameters */
	{
		srv::DescribeParameters::Request q;
		q.names = {"fixed"};
		auto r = call<srv::DescribeParameters>(node, "mros_z_node/describe_parameters", q);
		assert(r.descriptors.size() == 1 && r.descriptors[0].name == "fixed" &&
		       r.descriptors[0].read_only &&
		       r.descriptors[0].type == msg::ParameterType::PARAMETER_INTEGER);
		q.names = {"fixed", "nothing"};
		r = call<srv::DescribeParameters>(node, "mros_z_node/describe_parameters", q);
		assert(r.descriptors.empty());
	}

	/* list_parameters（ros2 param list は、prefixes なし、depth = 再帰） */
	{
		srv::ListParameters::Request q;
		q.depth = srv::ListParameters::Request::DEPTH_RECURSIVE;
		auto r = call<srv::ListParameters>(node, "mros_z_node/list_parameters", q);
		assert(r.result.names.size() == 8); /* my_parameter, count, gain, enabled, names, level, fixed, even */
		assert(r.result.names.front() == "count"); /* 名前順 */
		assert(r.result.prefixes.empty());

		/* '.' で区切った階層と、prefix、depth */
		node->declare_parameter<int>("motor.left.speed", 1);
		node->declare_parameter<int>("motor.right.speed", 2);
		node->declare_parameter<int>("motor.mode", 3);
		q.prefixes = {"motor"};
		q.depth = 0;
		r = call<srv::ListParameters>(node, "mros_z_node/list_parameters", q);
		assert(r.result.names.size() == 3);
		q.depth = 1;
		r = call<srv::ListParameters>(node, "mros_z_node/list_parameters", q);
		assert(r.result.names.size() == 1 && r.result.names[0] == "motor.mode");
		assert(!r.result.prefixes.empty());
	}

	/* undeclare */
	{
		int events = g_events;
		node->undeclare_parameter("level");
		assert(!node->has_parameter("level"));
		assert(g_events == events + 1 && last_event().deleted_parameters.size() == 1);
		node->undeclare_parameter("fixed"); /* read-only は、外せない */
		assert(node->has_parameter("fixed"));
	}

	rclcpp::shutdown();
	std::puts("TEST_PARAMETERS_OK");
	return 0;
}
