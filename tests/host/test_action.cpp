/*
 * PC 上のテスト: Action Server (#17)
 * 受信 → spin → 返信の流れ、get_result の保留、feedback / status の中身。C 層は代わりの実装。
 * 型ハッシュが ROS 2 と一致するかは、ここでは確かめられない（--verify-ros で確認する）。
 * 実行: tests/host/run.sh
 */
#include <cassert>
#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "example_interfaces/action/fibonacci.hpp"
#include "rclcpp/rclcpp.hpp"
#include "rclcpp_action/rclcpp_action.hpp"

using Bytes = std::vector<uint8_t>;

/* ---- C 層の代わり ---- */
struct mros_z_request {
	int id;
};
struct mros_z_publisher {
	std::string topic;
	std::vector<Bytes> sent;
};

struct FakeService {
	mros_z_request_cb_t cb;
	void *user;
	std::string type;
};

static std::map<std::string, FakeService> g_services;
static std::map<std::string, mros_z_publisher> g_pubs;
static std::map<int, Bytes> g_responses;
static std::vector<int> g_released;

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
	p->sent.emplace_back(d, d + n);
	return 0;
}
mros_z_service_t *mros_z_create_service_raw(const char *name, const char *type, const char *,
					    mros_z_request_cb_t cb, void *user)
{
	g_services[name] = FakeService{cb, user, type};
	return reinterpret_cast<mros_z_service_t *>(0x1);
}
int mros_z_service_respond_raw(mros_z_request_t *r, const uint8_t *d, size_t n)
{
	g_responses[r->id] = Bytes(d, d + n);
	return 0;
}
void mros_z_request_release(mros_z_request_t *r) { g_released.push_back(r->id); }
}

using Fibonacci = example_interfaces::action::Fibonacci;
using GoalHandle = rclcpp_action::ServerGoalHandle<Fibonacci>;
using Status = action_msgs::msg::GoalStatus;

static rclcpp_action::GoalUUID uuid(uint8_t n)
{
	rclcpp_action::GoalUUID id{};
	id[0] = n;
	id[15] = n;
	return id;
}

/* CDR: 00 01 00 00 | uuid 16 バイト | (order int32) */
static Bytes request(uint8_t n, const int32_t *order)
{
	Bytes b = {0, 1, 0, 0};
	auto id = uuid(n);

	b.insert(b.end(), id.begin(), id.end());
	if (order != nullptr) {
		for (int i = 0; i < 4; i++) {
			b.push_back(static_cast<uint8_t>(*order >> (8 * i)));
		}
	}
	return b;
}

static void deliver(const char *service, mros_z_request &h, const Bytes &cdr)
{
	auto &s = g_services.at(service);

	s.cb(&h, cdr.data(), cdr.size(), s.user);
}

struct ResultResponse {
	int8_t status;
	std::vector<int32_t> sequence;
};

static ResultResponse decode_result(const Bytes &b)
{
	mros_z::cdr::Reader r(b.data(), b.size());
	ResultResponse res{};
	Fibonacci::Result result;

	assert(r.ok());
	assert(mros_z::cdr::Codec<int8_t>::read(r, res.status));
	assert(mros_z::cdr::Codec<Fibonacci::Result>::read(r, result));
	res.sequence = result.sequence;
	return res;
}

int main()
{
	rclcpp::init(0, nullptr);
	auto node = rclcpp::Node::make_shared("mros_z_node");
	std::vector<std::shared_ptr<GoalHandle>> accepted;
	auto server = rclcpp_action::create_server<Fibonacci>(
		node, "fibonacci",
		[](const rclcpp_action::GoalUUID &, std::shared_ptr<const Fibonacci::Goal> g) {
			return g->order < 0 ? rclcpp_action::GoalResponse::REJECT
					    : rclcpp_action::GoalResponse::ACCEPT_AND_EXECUTE;
		},
		[](const std::shared_ptr<GoalHandle>) {
			return rclcpp_action::CancelResponse::ACCEPT;
		},
		[&](const std::shared_ptr<GoalHandle> h) { accepted.push_back(h); });

	assert(server);
	assert(g_services.size() == 3 && g_pubs.size() == 2);
	assert(g_services.count("fibonacci/_action/send_goal"));
	assert(g_services.count("fibonacci/_action/cancel_goal"));
	assert(g_services.count("fibonacci/_action/get_result"));
	assert(g_services.at("fibonacci/_action/send_goal").type ==
	       "example_interfaces::action::dds_::Fibonacci_SendGoal_");
	auto &feedback = g_pubs.at("fibonacci/_action/feedback");
	auto &status = g_pubs.at("fibonacci/_action/status");

	/* 受理: 返信は accepted=1 と stamp。コールバックは spin の中 */
	const int32_t order = 3;
	mros_z_request send{1};
	g_now_ms = 2500;
	deliver("fibonacci/_action/send_goal", send, request(1, &order));
	assert(accepted.empty() && g_responses.empty());
	rclcpp::spin_some(node);
	assert(accepted.size() == 1 && accepted[0]->get_goal()->order == 3);
	assert(accepted[0]->is_executing() && !accepted[0]->is_canceling());
	const Bytes ok = {0, 1, 0, 0, 1, 0, 0, 0, 2, 0, 0, 0, 0x00, 0x65, 0xcd, 0x1d};
	assert(g_responses.at(1) == ok);
	assert(status.sent.size() == 1);

	/* 実行中の get_result は、返信せずに保留する */
	mros_z_request get{2};
	deliver("fibonacci/_action/get_result", get, request(1, nullptr));
	rclcpp::spin_some(node);
	assert(g_responses.count(2) == 0 && g_released.empty());

	/* feedback: uuid 16 バイト + int32[] */
	auto fb = std::make_shared<Fibonacci::Feedback>();
	fb->sequence = {0, 1, 1};
	accepted[0]->publish_feedback(fb);
	assert(feedback.sent.size() == 1);
	assert(feedback.sent[0].size() == 4 + 16 + 4 + 3 * 4);
	assert(feedback.sent[0][4] == 1 && feedback.sent[0][19] == 1 && feedback.sent[0][20] == 3);

	/* succeed: status を出して、保留していた get_result に返す */
	auto result = std::make_shared<Fibonacci::Result>();
	result->sequence = {0, 1, 1, 2};
	accepted[0]->succeed(result);
	assert(status.sent.size() == 2);
	{
		mros_z::cdr::Reader r(status.sent[1].data(), status.sent[1].size());
		action_msgs::msg::GoalStatusArray a;

		assert(mros_z::cdr::Codec<action_msgs::msg::GoalStatusArray>::read(r, a));
		assert(a.status_list.size() == 1);
		assert(a.status_list[0].status == Status::STATUS_SUCCEEDED);
		assert(a.status_list[0].goal_info.goal_id.uuid == uuid(1));
	}
	auto res = decode_result(g_responses.at(2));
	assert(res.status == Status::STATUS_SUCCEEDED && res.sequence == result->sequence);

	/* 終わった後の feedback と succeed は無視する */
	accepted[0]->publish_feedback(fb);
	accepted[0]->succeed(result);
	assert(feedback.sent.size() == 1 && status.sent.size() == 2);

	/* 終わった後の get_result は、すぐ返す */
	mros_z_request late{3};
	deliver("fibonacci/_action/get_result", late, request(1, nullptr));
	rclcpp::spin_some(node);
	assert(decode_result(g_responses.at(3)).status == Status::STATUS_SUCCEEDED);

	/* 知らない Goal は UNKNOWN */
	mros_z_request unknown{4};
	deliver("fibonacci/_action/get_result", unknown, request(9, nullptr));
	rclcpp::spin_some(node);
	res = decode_result(g_responses.at(4));
	assert(res.status == Status::STATUS_UNKNOWN && res.sequence.empty());

	/* 拒否と、同じ ID の再送は accepted=0 */
	const int32_t bad = -1;
	mros_z_request rejected{5}, duplicated{6};
	deliver("fibonacci/_action/send_goal", rejected, request(2, &bad));
	deliver("fibonacci/_action/send_goal", duplicated, request(1, &order));
	rclcpp::spin_some(node);
	assert(g_responses.at(5)[4] == 0 && g_responses.at(6)[4] == 0);
	assert(accepted.size() == 1);

	/* Cancel は未対応: ERROR_REJECTED (1) と、空の一覧 */
	mros_z_request cancel{7};
	deliver("fibonacci/_action/cancel_goal", cancel, Bytes{0, 1, 0, 0});
	rclcpp::spin_some(node);
	const Bytes rej = {0, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0};
	assert(g_responses.at(7) == rej);

	/* Goal の枠（4）: 実行中が埋まったら断る。完了済みは捨てて受ける */
	std::vector<mros_z_request> many(5);
	for (int i = 0; i < 5; i++) {
		many[i].id = 10 + i;
		deliver("fibonacci/_action/send_goal", many[i], request(10 + i, &order));
		rclcpp::spin_some(node);
	}
	for (int i = 0; i < 4; i++) {
		assert(g_responses.at(10 + i)[4] == 1);
	}
	assert(g_responses.at(14)[4] == 0);

	/* 保留する get_result は 2 つまで（枠 4 - 2）。超えた分は解放する */
	mros_z_request w1{20}, w2{21}, w3{22};
	deliver("fibonacci/_action/get_result", w1, request(10, nullptr));
	deliver("fibonacci/_action/get_result", w2, request(10, nullptr));
	deliver("fibonacci/_action/get_result", w3, request(11, nullptr));
	rclcpp::spin_some(node);
	assert(g_released.size() == 1 && g_released[0] == 22);
	accepted[1]->abort(result);
	assert(decode_result(g_responses.at(20)).status == Status::STATUS_ABORTED);
	assert(decode_result(g_responses.at(21)).status == Status::STATUS_ABORTED);

	/* 壊れた Request は、返信せずに解放する */
	g_released.clear();
	mros_z_request broken{30};
	deliver("fibonacci/_action/send_goal", broken, Bytes{0, 1, 0, 0, 1, 2});
	assert(g_released.size() == 1 && g_released[0] == 30);

	rclcpp::shutdown();
	std::puts("TEST_ACTION_OK");
	return 0;
}
