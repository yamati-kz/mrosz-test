/*
 * PC 上のテスト: Action Client (#29)
 * C 層の代わりで、Client の呼び出しを実機確認済みの Action Server につないで往復させる。
 * 実行: tests/host/run.sh
 */
#include <cassert>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <list>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "example_interfaces/action/fibonacci.hpp"
#include "rclcpp/rclcpp.hpp"
#include "rclcpp_action/rclcpp_action.hpp"

using namespace std::chrono_literals;
using Bytes = std::vector<uint8_t>;

/* ---- C 層の代わり ---- */
struct mros_z_client {
	std::string name, type;
	mros_z_response_cb_t cb;
	void *user;
};
struct mros_z_request {
	mros_z_client *client;
	int64_t seq;
};
struct mros_z_publisher {
	std::string topic;
};

struct Endpoint {
	mros_z_request_cb_t cb;
	void *user;
	std::string type;
};

static std::map<std::string, Endpoint> g_services;
static std::map<std::string, std::pair<mros_z_raw_cb_t, void *>> g_subs;
static std::map<std::string, mros_z_publisher> g_pubs;
static std::list<mros_z_client> g_clients;
static std::list<mros_z_request> g_requests;
static std::map<std::string, uint32_t> g_timeouts;
static bool g_busy, g_silent;

extern "C" {
int mros_z_init(const char *) { return 0; }
void mros_z_fini(void) {}
mros_z_publisher_t *mros_z_create_publisher_raw(const char *topic, const char *, const char *)
{
	g_pubs[topic].topic = topic;
	return &g_pubs[topic];
}
int mros_z_publish_raw(mros_z_publisher_t *p, const uint8_t *d, size_t n)
{
	auto it = g_subs.find(p->topic);

	if (it != g_subs.end()) {
		it->second.first(d, n, it->second.second);
	}
	return 0;
}
mros_z_subscription_t *mros_z_create_subscription_raw(const char *topic, const char *,
						      const char *, mros_z_raw_cb_t cb, void *user)
{
	g_subs[topic] = {cb, user};
	return reinterpret_cast<mros_z_subscription_t *>(0x1);
}
mros_z_service_t *mros_z_create_service_raw(const char *name, const char *type, const char *,
					    mros_z_request_cb_t cb, void *user)
{
	g_services[name] = Endpoint{cb, user, type};
	return reinterpret_cast<mros_z_service_t *>(0x1);
}
int mros_z_service_respond_raw(mros_z_request_t *r, const uint8_t *d, size_t n)
{
	r->client->cb(r->seq, d, n, r->client->user);
	return 0;
}
void mros_z_request_release(mros_z_request_t *r) { r->client->cb(r->seq, nullptr, 0, r->client->user); }
mros_z_client_t *mros_z_create_client_raw(const char *name, const char *type, const char *,
					  mros_z_response_cb_t cb, void *user)
{
	g_clients.push_back({name, type, cb, user});
	return &g_clients.back();
}
int mros_z_client_call_raw(mros_z_client_t *c, int64_t seq, const uint8_t *d, size_t n,
			   uint32_t timeout_ms)
{
	g_timeouts[c->name] = timeout_ms;
	if (g_busy) {
		return -EBUSY;
	}
	if (g_silent) {
		c->cb(seq, nullptr, 0, c->user);
		return 0;
	}

	auto &s = g_services.at(c->name);

	assert(s.type == c->type);
	g_requests.push_back({c, seq});
	s.cb(&g_requests.back(), d, n, s.user);
	return 0;
}
int mros_z_client_server_is_ready(mros_z_client_t *c, uint32_t)
{
	return g_services.count(c->name) ? 1 : 0;
}
}

using Fibonacci = example_interfaces::action::Fibonacci;
using ServerHandle = rclcpp_action::ServerGoalHandle<Fibonacci>;
using Client = rclcpp_action::Client<Fibonacci>;
using GoalHandle = rclcpp_action::ClientGoalHandle<Fibonacci>;
using Code = rclcpp_action::ResultCode;
using Status = action_msgs::msg::GoalStatus;

int main()
{
	rclcpp::init(0, nullptr);
	auto node = rclcpp::Node::make_shared("mros_z_node");
	auto client = rclcpp_action::create_client<Fibonacci>(node, "fibonacci");

	assert(client && g_clients.size() == 3 && g_subs.size() == 2);
	assert(!client->action_server_is_ready() && !client->wait_for_action_server(1s));

	std::vector<std::shared_ptr<ServerHandle>> accepted;
	auto server = rclcpp_action::create_server<Fibonacci>(
		node, "fibonacci",
		[](const rclcpp_action::GoalUUID &, std::shared_ptr<const Fibonacci::Goal> g) {
			return g->order < 0 ? rclcpp_action::GoalResponse::REJECT
					    : rclcpp_action::GoalResponse::ACCEPT_AND_EXECUTE;
		},
		[](const std::shared_ptr<ServerHandle>) {
			return rclcpp_action::CancelResponse::ACCEPT;
		},
		[&](const std::shared_ptr<ServerHandle> h) { accepted.push_back(h); });

	assert(server && client->wait_for_action_server(1s));

	auto spin = [&] {
		for (int i = 0; i < 5; i++) {
			rclcpp::spin_some(node);
		}
	};
	int responses = 0, feedbacks = 0, results = 0;
	GoalHandle::SharedPtr handle;
	GoalHandle::WrappedResult last;
	Client::SendGoalOptions options;

	options.goal_response_callback = [&](const GoalHandle::SharedPtr &h) {
		responses++;
		handle = h;
	};
	options.feedback_callback = [&](GoalHandle::SharedPtr h,
					const std::shared_ptr<const Fibonacci::Feedback> f) {
		assert(h == handle);
		assert((f->sequence == std::vector<int32_t>{0, 1, 1}));
		feedbacks++;
	};
	options.result_callback = [&](const GoalHandle::WrappedResult &r) {
		results++;
		last = r;
	};

	Fibonacci::Goal goal;
	auto feedback = std::make_shared<Fibonacci::Feedback>();
	auto result = std::make_shared<Fibonacci::Result>();

	goal.order = 3;
	feedback->sequence = {0, 1, 1};
	result->sequence = {0, 1, 1, 2};

	/* 受理 -> feedback -> 結果。get_result は長い時間切れで送る */
	auto sent = client->async_send_goal(goal, options);
	assert(!sent.is_ready() && responses == 0);
	spin();
	assert(sent.is_ready() && responses == 1 && handle && sent.get() == handle);
	assert(accepted.size() == 1 && accepted[0]->get_goal()->order == 3);
	assert(accepted[0]->get_goal_id() == handle->get_goal_id());
	assert(g_timeouts.at("fibonacci/_action/send_goal") == 0);
	assert(g_timeouts.at("fibonacci/_action/get_result") == UINT32_MAX);
	auto done = client->async_get_result(handle);
	accepted[0]->publish_feedback(feedback);
	spin();
	assert(feedbacks == 1 && results == 0 && !done.is_ready());
	assert(handle->get_status() == Status::STATUS_EXECUTING);
	accepted[0]->succeed(result);
	spin();
	assert(results == 1 && last.code == Code::SUCCEEDED);
	assert(last.result->sequence == result->sequence);
	assert(done.is_ready() && done.get()->code == Code::SUCCEEDED);
	assert(handle->get_status() == Status::STATUS_SUCCEEDED);

	/* 拒否: future は ready で nullptr、結果は待たない */
	goal.order = -1;
	auto rejected = client->async_send_goal(goal, options);
	spin();
	assert(rejected.is_ready() && !rejected.get() && responses == 2 && !handle);
	assert(results == 1);

	/* Cancel */
	goal.order = 3;
	client->async_send_goal(goal, options);
	spin();
	int cancels = 0;
	auto canceling = client->async_cancel_goal(handle, [&](std::shared_ptr<Client::CancelResponse> r) {
		cancels++;
		assert(r->goals_canceling.size() == 1);
	});
	spin();
	assert(cancels == 1 && canceling.is_ready());
	assert(canceling.get()->return_code == Client::CancelResponse::ERROR_NONE);
	assert(accepted[1]->is_canceling() && handle->get_status() == Status::STATUS_CANCELING);
	accepted[1]->canceled(result);
	spin();
	assert(results == 2 && last.code == Code::CANCELED);

	/* すべて Cancel */
	client->async_send_goal(goal, options);
	spin();
	auto all = client->async_cancel_all_goals();
	spin();
	assert(all.is_ready() && all.get()->goals_canceling.size() == 1);
	accepted[2]->canceled(result);
	spin();
	assert(results == 3 && last.code == Code::CANCELED);

	/* send_goal の返事なし / 送れない: failed になり、コールバックは呼ばない */
	g_silent = true;
	auto silent = client->async_send_goal(goal, options);
	spin();
	assert(silent.failed() && responses == 4);
	g_silent = false;
	g_busy = true;
	auto busy = client->async_send_goal(goal, options);
	spin();
	assert(busy.failed() && responses == 4);
	g_busy = false;

	/* get_result の返事なし: UNKNOWN で呼ぶ */
	Client::SendGoalOptions no_result;
	auto plain = client->async_send_goal(goal, no_result);
	spin();
	g_silent = true;
	GoalHandle::WrappedResult lost;
	auto lost_future = client->async_get_result(
		plain.get(), [&](const GoalHandle::WrappedResult &r) { lost = r; results++; });
	spin();
	assert(lost_future.failed() && results == 4 && lost.code == Code::UNKNOWN);
	g_silent = false;

	/* nullptr の handle は failed */
	assert(client->async_cancel_goal(nullptr).failed());
	assert(client->async_get_result(nullptr).failed());

	rclcpp::shutdown();
	std::puts("TEST_ACTION_CLIENT_OK");
	return 0;
}
