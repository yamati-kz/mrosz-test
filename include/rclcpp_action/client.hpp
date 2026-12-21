/*
 * rclcpp_action 互換: Action Client (#29: send_goal、feedback、get_result、cancel_goal)
 *
 * ROS 2 チュートリアルの Fibonacci Action Client と同じ書き方。
 *
 *   auto client = rclcpp_action::create_client<Fibonacci>(node, "fibonacci");
 *   client->wait_for_action_server(10s);
 *   rclcpp_action::Client<Fibonacci>::SendGoalOptions options;
 *   options.goal_response_callback = ...;  // 拒否されたときは nullptr
 *   options.feedback_callback = ...;
 *   options.result_callback = ...;
 *   client->async_send_goal(goal, options);
 *
 * スレッド: 受信は zenoh のスレッドで 1 本のキューに到着順で積み、変換とコールバックは
 * spin を呼んだスレッドで行う。Client と future は、spin のスレッドから使うこと。
 *
 * ROS 2 との違い:
 *  - 返す future は std::future ではない（get は待たない。spin_until_future_complete は使える）
 *  - send_goal と cancel_goal に返事がないと（10 秒の時間切れなど）、future の failed() が
 *    true になり、コールバックは呼ばない
 *  - get_result が返事なしで終わったとき（Server が止まったなど）は、result_callback を
 *    ResultCode::UNKNOWN で呼ぶ
 */
#ifndef RCLCPP_ACTION_CLIENT_HPP_
#define RCLCPP_ACTION_CLIENT_HPP_

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <zephyr/kernel.h>
#include <zephyr/random/random.h>
#include <zephyr/sys/printk.h>

#include <mros_z/mros_z.h>

#include "action_msgs/msg/goal_status_array.hpp"
#include "action_msgs/srv/cancel_goal.hpp"
#include "rclcpp/rclcpp.hpp"
#include "rclcpp_action/types.hpp"
#include "unique_identifier_msgs/msg/uuid.hpp"

namespace rclcpp_action {

enum class ResultCode : int8_t { UNKNOWN = 0, SUCCEEDED = 4, CANCELED = 5, ABORTED = 6 };

/* async_* の戻り値。値が nullptr でも ready のことがある（Goal が拒否されたとき） */
template <typename T>
class Future {
public:
	struct State {
		std::shared_ptr<T> value;
		bool ready = false;
		bool failed = false;
	};

	Future() = default;
	explicit Future(std::shared_ptr<State> state) : state_(std::move(state)) {}

	bool valid() const { return state_ != nullptr; }
	bool is_ready() const { return state_ && state_->ready; }
	/* 返事がないまま終わった */
	bool failed() const { return state_ && state_->failed; }
	std::shared_ptr<T> get() const { return state_ ? state_->value : nullptr; }

private:
	std::shared_ptr<State> state_;
};

template <typename ActionT>
class Client;

template <typename ActionT>
class ClientGoalHandle {
public:
	using SharedPtr = std::shared_ptr<ClientGoalHandle<ActionT>>;
	using Result = typename ActionT::Result;
	using Feedback = typename ActionT::Feedback;

	struct WrappedResult {
		GoalUUID goal_id{};
		ResultCode code = ResultCode::UNKNOWN;
		std::shared_ptr<Result> result;
	};

	const GoalUUID &get_goal_id() const { return id_; }
	/* action_msgs::msg::GoalStatus の STATUS_* */
	int8_t get_status() const { return status_; }

private:
	friend class Client<ActionT>;

	using FeedbackCallback =
		std::function<void(SharedPtr, const std::shared_ptr<const Feedback>)>;
	using ResultCallback = std::function<void(const WrappedResult &)>;

	GoalUUID id_{};
	int8_t status_ = action_msgs::msg::GoalStatus::STATUS_ACCEPTED;
	FeedbackCallback on_feedback_;
	ResultCallback on_result_;
	/* get_result を送ったら、結果の置き場ができる */
	std::shared_ptr<typename Future<WrappedResult>::State> result_;
};

template <typename ActionT>
class Client : public rclcpp::ServiceBase {
public:
	using SharedPtr = std::shared_ptr<Client<ActionT>>;
	using Goal = typename ActionT::Goal;
	using Result = typename ActionT::Result;
	using Feedback = typename ActionT::Feedback;
	using GoalHandle = ClientGoalHandle<ActionT>;
	using WrappedResult = typename GoalHandle::WrappedResult;
	using CancelRequest = action_msgs::srv::CancelGoal::Request;
	using CancelResponse = action_msgs::srv::CancelGoal::Response;
	using CancelCallback = std::function<void(std::shared_ptr<CancelResponse>)>;
	using ResultCallback = typename GoalHandle::ResultCallback;
	using Info = mros_z::ActionInfo<ActionT>;

	struct SendGoalOptions {
		std::function<void(typename GoalHandle::SharedPtr)> goal_response_callback;
		typename GoalHandle::FeedbackCallback feedback_callback;
		ResultCallback result_callback;
	};

	/* 溜めておく feedback と status の数。超えたら古いものから捨てる */
	static constexpr std::size_t kTopicDepth = 10;

	Client() { k_mutex_init(&mutex_); }
	Client(const Client &) = delete;
	Client &operator=(const Client &) = delete;

	/* C 層に 3 つの Client と 2 つの Subscription を作る。全部できたら true */
	bool start(const std::string &name)
	{
		const std::string base = name + "/_action/";
		using Cancel = mros_z::ServiceInfo<action_msgs::srv::CancelGoal>;
		using Status = mros_z::Info<action_msgs::msg::GoalStatusArray>;

		send_goal_ = mros_z_create_client_raw((base + "send_goal").c_str(),
						      Info::send_goal_type_name,
						      Info::send_goal_type_hash, &on_send_goal,
						      this);
		cancel_goal_ = mros_z_create_client_raw((base + "cancel_goal").c_str(),
							Cancel::type_name, Cancel::type_hash,
							&on_cancel_goal, this);
		get_result_ = mros_z_create_client_raw((base + "get_result").c_str(),
						       Info::get_result_type_name,
						       Info::get_result_type_hash, &on_get_result,
						       this);
		return send_goal_ != nullptr && cancel_goal_ != nullptr && get_result_ != nullptr &&
		       mros_z_create_subscription_raw((base + "feedback").c_str(),
						      Info::feedback_type_name,
						      Info::feedback_type_hash, &on_feedback,
						      this) != nullptr &&
		       mros_z_create_subscription_raw((base + "status").c_str(), Status::type_name,
						      Status::type_hash, &on_status,
						      this) != nullptr;
	}

	bool action_server_is_ready() const { return servers_ready(0); }

	/* Server が見つかるまで、最長 timeout 待つ。負（既定）なら見つかるまで待つ */
	template <typename RepT = int64_t, typename PeriodT = std::milli>
	bool wait_for_action_server(std::chrono::duration<RepT, PeriodT> timeout =
					    std::chrono::duration<RepT, PeriodT>(-1))
	{
		const bool infinite = timeout.count() < 0;
		int64_t remaining =
			std::chrono::duration_cast<std::chrono::milliseconds>(timeout).count();

		while (rclcpp::ok()) {
			const int64_t start = k_uptime_get();
			/* 3 つの Service を順に待つので、1 つあたりは残り時間の 1/3 まで */
			const int64_t probe =
				infinite ? kProbeMs
					 : std::max<int64_t>(std::min<int64_t>(remaining / 3, kProbeMs),
							     0);

			if (servers_ready(static_cast<uint32_t>(probe))) {
				return true;
			}
			if (!infinite && remaining <= 0) {
				return false;
			}
			k_sleep(K_MSEC(kRetryMs));
			remaining -= std::max<int64_t>(k_uptime_get() - start, kRetryMs);
		}
		return false;
	}

	Future<GoalHandle> async_send_goal(const Goal &goal,
					   const SendGoalOptions &options = SendGoalOptions())
	{
		auto state = std::make_shared<typename Future<GoalHandle>::State>();
		const GoalUUID id = new_goal_id();
		const int64_t seq = next_seq_++;
		mros_z::cdr::Writer w;

		/* SendGoal_Request: UUID goal_id、Goal goal */
		write_uuid(w, id);
		mros_z::cdr::Codec<Goal>::write(w, goal);
		/* 返事は送信の直後に別のスレッドから届くことがあるので、先に登録する */
		sending_[seq] = PendingGoal{id, state, options};
		call(send_goal_, Kind::GoalResponse, seq, w, 0);
		return Future<GoalHandle>(state);
	}

	/* 同じ Goal に何度呼んでも、get_result を送るのは 1 回だけ */
	Future<WrappedResult> async_get_result(typename GoalHandle::SharedPtr goal_handle,
					       ResultCallback callback = nullptr)
	{
		if (!goal_handle) {
			return failed_future<WrappedResult>();
		}
		if (callback) {
			goal_handle->on_result_ = std::move(callback);
		}
		if (goal_handle->result_) {
			/* すでに結果が出ていれば、ここで呼ぶ */
			if (callback && goal_handle->result_->value) {
				goal_handle->on_result_(*goal_handle->result_->value);
			}
			return Future<WrappedResult>(goal_handle->result_);
		}

		auto state = std::make_shared<typename Future<WrappedResult>::State>();
		const int64_t seq = next_seq_++;
		mros_z::cdr::Writer w;

		goal_handle->result_ = state;
		write_uuid(w, goal_handle->id_);
		waiting_[seq] = goal_handle;
		call(get_result_, Kind::Result, seq, w, kResultTimeoutMs);
		return Future<WrappedResult>(state);
	}

	Future<CancelResponse> async_cancel_goal(typename GoalHandle::SharedPtr goal_handle,
						 CancelCallback callback = nullptr)
	{
		if (!goal_handle) {
			return failed_future<CancelResponse>();
		}
		return cancel(goal_handle->id_, std::move(callback));
	}

	/* Server で実行中の Goal を、ほかの Client が送ったものも含めて全部 Cancel する */
	Future<CancelResponse> async_cancel_all_goals(CancelCallback callback = nullptr)
	{
		return cancel(GoalUUID{}, std::move(callback));
	}

	void execute_pending() override
	{
		for (;;) {
			Event e;
			bool found = false;

			k_mutex_lock(&mutex_, K_FOREVER);
			if (!events_.empty()) {
				e = std::move(events_.front());
				events_.pop_front();
				found = true;
			}
			k_mutex_unlock(&mutex_);

			if (!found) {
				return;
			}
			switch (e.kind) {
			case Kind::GoalResponse:
				handle_goal_response(e);
				break;
			case Kind::Result:
				handle_result(e);
				break;
			case Kind::CancelResponse:
				handle_cancel_response(e);
				break;
			case Kind::Feedback:
				handle_feedback(e);
				break;
			case Kind::Status:
				handle_status(e);
				break;
			}
		}
	}

private:
	static constexpr int64_t kProbeMs = 500;
	static constexpr int64_t kRetryMs = 100;
	/*
	 * get_result の返事は Goal が終わるまで来ないので、zenoh の既定（10 秒）では足りない。
	 * 実質、無期限（約 49 日）にする。Server が止まれば、ルータが問い合わせを終わらせる。
	 */
	static constexpr uint32_t kResultTimeoutMs = UINT32_MAX;

	enum class Kind { GoalResponse, Result, CancelResponse, Feedback, Status };

	struct Event {
		Kind kind = Kind::Status;
		int64_t seq = 0;
		std::vector<uint8_t> cdr; /* 返事の場合、空なら返事なし */
	};

	struct PendingGoal {
		GoalUUID id{};
		std::shared_ptr<typename Future<GoalHandle>::State> state;
		SendGoalOptions options;
	};

	struct PendingCancel {
		std::shared_ptr<typename Future<CancelResponse>::State> state;
		CancelCallback callback;
	};

	template <typename T>
	static Future<T> failed_future()
	{
		auto state = std::make_shared<typename Future<T>::State>();

		state->failed = true;
		return Future<T>(state);
	}

	static GoalUUID new_goal_id()
	{
		GoalUUID id{};

		sys_rand_get(id.data(), id.size());
		id[6] = static_cast<uint8_t>((id[6] & 0x0f) | 0x40); /* UUID version 4 */
		id[8] = static_cast<uint8_t>((id[8] & 0x3f) | 0x80);
		return id;
	}

	static void write_uuid(mros_z::cdr::Writer &w, const GoalUUID &id)
	{
		unique_identifier_msgs::msg::UUID msg;

		msg.uuid = id;
		mros_z::cdr::Codec<unique_identifier_msgs::msg::UUID>::write(w, msg);
	}

	bool servers_ready(uint32_t wait_ms) const
	{
		return mros_z_client_server_is_ready(send_goal_, wait_ms) == 1 &&
		       mros_z_client_server_is_ready(cancel_goal_, wait_ms) == 1 &&
		       mros_z_client_server_is_ready(get_result_, wait_ms) == 1;
	}

	/* 送れなかったときも、返事なしと同じ道で spin の中で扱う */
	void call(mros_z_client_t *client, Kind kind, int64_t seq, const mros_z::cdr::Writer &w,
		  uint32_t timeout_ms)
	{
		const int ret =
			mros_z_client_call_raw(client, seq, w.data(), w.size(), timeout_ms);

		if (ret != 0) {
			printk("[WARN] [mros_z]: action call failed: %d\n", ret);
			push(kind, seq, nullptr, 0);
		}
	}

	Future<CancelResponse> cancel(const GoalUUID &id, CancelCallback callback)
	{
		auto state = std::make_shared<typename Future<CancelResponse>::State>();
		const int64_t seq = next_seq_++;
		CancelRequest request;
		mros_z::cdr::Writer w;

		request.goal_info.goal_id.uuid = id; /* 時刻は 0 */
		mros_z::cdr::Codec<CancelRequest>::write(w, request);
		canceling_[seq] = PendingCancel{state, std::move(callback)};
		call(cancel_goal_, Kind::CancelResponse, seq, w, 0);
		return Future<CancelResponse>(state);
	}

	/* ---- zenoh のスレッド。ここではキューに積むだけ ---- */

	void push(Kind kind, int64_t seq, const uint8_t *data, size_t len)
	{
		Event e;

		e.kind = kind;
		e.seq = seq;
		if (data != nullptr) {
			e.cdr.assign(data, data + len);
		}

		k_mutex_lock(&mutex_, K_FOREVER);
		if (is_topic(kind)) {
			/* 返事は捨てない。feedback と status だけ、数を抑える */
			std::size_t count = 0;
			auto oldest = events_.end();

			for (auto it = events_.begin(); it != events_.end(); ++it) {
				if (is_topic(it->kind)) {
					if (count++ == 0) {
						oldest = it;
					}
				}
			}
			if (count >= kTopicDepth) {
				events_.erase(oldest);
			}
		}
		events_.push_back(std::move(e));
		k_mutex_unlock(&mutex_);

		k_sem_give(&rclcpp::detail::wake_sem());
	}

	static bool is_topic(Kind k) { return k == Kind::Feedback || k == Kind::Status; }

	static Client *self(void *arg) { return static_cast<Client *>(arg); }

	static void on_send_goal(int64_t seq, const uint8_t *d, size_t n, void *arg)
	{
		self(arg)->push(Kind::GoalResponse, seq, d, n);
	}
	static void on_cancel_goal(int64_t seq, const uint8_t *d, size_t n, void *arg)
	{
		self(arg)->push(Kind::CancelResponse, seq, d, n);
	}
	static void on_get_result(int64_t seq, const uint8_t *d, size_t n, void *arg)
	{
		self(arg)->push(Kind::Result, seq, d, n);
	}
	static void on_feedback(const uint8_t *d, size_t n, void *arg)
	{
		self(arg)->push(Kind::Feedback, 0, d, n);
	}
	static void on_status(const uint8_t *d, size_t n, void *arg)
	{
		self(arg)->push(Kind::Status, 0, d, n);
	}

	/* ---- spin のスレッド。コールバックから次の呼び出しをしてもよいように、先に取り出す ---- */

	void handle_goal_response(const Event &e)
	{
		auto it = sending_.find(e.seq);

		if (it == sending_.end()) {
			return;
		}

		PendingGoal pending = std::move(it->second);

		sending_.erase(it);

		/* SendGoal_Response: bool accepted、builtin_interfaces/Time stamp */
		bool accepted = false;
		mros_z::cdr::Reader r(e.cdr.data(), e.cdr.size());

		if (e.cdr.empty() || !r.ok() || !mros_z::cdr::Codec<bool>::read(r, accepted)) {
			printk("[WARN] [mros_z]: no response to send_goal\n");
			pending.state->failed = true;
			return;
		}

		typename GoalHandle::SharedPtr goal;

		if (accepted) {
			goal = std::make_shared<GoalHandle>();
			goal->id_ = pending.id;
			goal->on_feedback_ = std::move(pending.options.feedback_callback);
			goal->on_result_ = std::move(pending.options.result_callback);
			goals_[goal->id_] = goal;
		}
		pending.state->value = goal;
		pending.state->ready = true;
		if (goal && goal->on_result_) {
			async_get_result(goal);
		}
		if (pending.options.goal_response_callback) {
			pending.options.goal_response_callback(goal);
		}
	}

	void handle_result(const Event &e)
	{
		auto it = waiting_.find(e.seq);

		if (it == waiting_.end()) {
			return;
		}

		auto goal = std::move(it->second);

		waiting_.erase(it);

		/* GetResult_Response: int8 status、Result result */
		auto wrapped = std::make_shared<WrappedResult>();
		int8_t status = 0;
		mros_z::cdr::Reader r(e.cdr.data(), e.cdr.size());

		wrapped->goal_id = goal->id_;
		wrapped->result = std::make_shared<Result>();

		const bool ok = !e.cdr.empty() && r.ok() &&
				mros_z::cdr::Codec<int8_t>::read(r, status) &&
				mros_z::cdr::Codec<Result>::read(r, *wrapped->result) && r.ok();

		if (ok) {
			wrapped->code = static_cast<ResultCode>(status);
			goal->status_ = status;
			goal->result_->value = wrapped;
			goal->result_->ready = true;
		} else {
			printk("[WARN] [mros_z]: no response to get_result\n");
			wrapped->result = std::make_shared<Result>();
			goal->status_ = action_msgs::msg::GoalStatus::STATUS_UNKNOWN;
			goal->result_->failed = true;
		}
		goals_.erase(goal->id_);
		if (goal->on_result_) {
			goal->on_result_(*wrapped);
		}
	}

	void handle_cancel_response(const Event &e)
	{
		auto it = canceling_.find(e.seq);

		if (it == canceling_.end()) {
			return;
		}

		PendingCancel pending = std::move(it->second);

		canceling_.erase(it);

		auto response = std::make_shared<CancelResponse>();
		mros_z::cdr::Reader r(e.cdr.data(), e.cdr.size());

		if (e.cdr.empty() || !r.ok() ||
		    !mros_z::cdr::Codec<CancelResponse>::read(r, *response) || !r.ok()) {
			printk("[WARN] [mros_z]: no response to cancel_goal\n");
			pending.state->failed = true;
			return;
		}
		pending.state->value = response;
		pending.state->ready = true;
		if (pending.callback) {
			pending.callback(response);
		}
	}

	/* FeedbackMessage: UUID goal_id、Feedback feedback。ほかの Client の Goal は無視する */
	void handle_feedback(const Event &e)
	{
		unique_identifier_msgs::msg::UUID uuid;
		auto feedback = std::make_shared<Feedback>();
		mros_z::cdr::Reader r(e.cdr.data(), e.cdr.size());

		if (!r.ok() || !mros_z::cdr::Codec<unique_identifier_msgs::msg::UUID>::read(r, uuid)) {
			return;
		}

		auto it = goals_.find(uuid.uuid);

		if (it == goals_.end() || !it->second->on_feedback_) {
			return;
		}
		if (!mros_z::cdr::Codec<Feedback>::read(r, *feedback) || !r.ok()) {
			printk("[WARN] [mros_z]: dropped a feedback that could not be decoded\n");
			return;
		}

		auto goal = it->second;

		goal->on_feedback_(goal, feedback);
	}

	void handle_status(const Event &e)
	{
		action_msgs::msg::GoalStatusArray array;
		mros_z::cdr::Reader r(e.cdr.data(), e.cdr.size());

		if (!r.ok() ||
		    !mros_z::cdr::Codec<action_msgs::msg::GoalStatusArray>::read(r, array)) {
			return;
		}
		for (const auto &s : array.status_list) {
			auto it = goals_.find(s.goal_info.goal_id.uuid);

			if (it == goals_.end()) {
				continue;
			}
			it->second->status_ = s.status;
			/* 結果を待っていない Goal は、終わったら忘れる */
			if (!it->second->result_ &&
			    s.status >= action_msgs::msg::GoalStatus::STATUS_SUCCEEDED) {
				goals_.erase(it);
			}
		}
	}

	mros_z_client_t *send_goal_ = nullptr;
	mros_z_client_t *cancel_goal_ = nullptr;
	mros_z_client_t *get_result_ = nullptr;

	/* ここから下の表は、spin のスレッドだけが触る */
	int64_t next_seq_ = 1;
	std::map<int64_t, PendingGoal> sending_;
	std::map<int64_t, typename GoalHandle::SharedPtr> waiting_;
	std::map<int64_t, PendingCancel> canceling_;
	std::map<GoalUUID, typename GoalHandle::SharedPtr> goals_;

	struct k_mutex mutex_;
	std::deque<Event> events_;
};

/*
 * rclcpp_action::create_client<ActionT>(this, "name")
 * node は rclcpp::Node のポインタか shared_ptr。失敗時は nullptr（例外は使わない）。
 */
template <typename ActionT, typename NodeT>
typename Client<ActionT>::SharedPtr create_client(NodeT &&node, const std::string &name)
{
	static_assert(mros_z::feature::enabled<ActionT>(mros_z::feature::client),
		      "mros-z: CONFIG_MROS_Z_CLIENT=y が必要です（prj.conf）");
	static_assert(mros_z::feature::enabled<ActionT>(mros_z::feature::subscription),
		      "mros-z: CONFIG_MROS_Z_SUBSCRIPTION=y が必要です（prj.conf）");
	auto client = std::make_shared<Client<ActionT>>();
	const bool ok = client->start(name);

	/* 途中で失敗しても、作れた分は client を指し続けるので、ノードに持たせて解放しない */
	node->add_waitable(client);
	return ok ? client : nullptr;
}

} // namespace rclcpp_action

#endif /* RCLCPP_ACTION_CLIENT_HPP_ */
