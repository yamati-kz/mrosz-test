/*
 * rclcpp_action 互換: Action Server (#17: Goal → Feedback → Result、Cancel)
 * Action Client (#29) は rclcpp_action/client.hpp（このヘッダから include する）。
 *
 * ROS 2 の Action は、3 つの Service と 2 つの Topic でできている（<name>/_action/ の下）。
 *   send_goal / cancel_goal / get_result、feedback / status
 * get_result は、Goal が終わるまで返信を保留するので、rclcpp::Service ではなく C API を直接使う。
 *
 * スレッド: 受信は zenoh のスレッドでキューに積むだけで、コールバックは spin を呼んだ
 * スレッドで実行する。ServerGoalHandle の publish_feedback / succeed / abort / canceled は、
 * 別のスレッド（std::thread、#30）からも呼べる。Goal の状態は state_ のロックで守り、
 * ロックを持ったままユーザのコールバックは呼ばない。
 *
 * 今の制限:
 *  - Cancel の時刻指定は、受理時刻（起動からの経過時間）と比べる。ROS 2 側の時刻とは合わないので、
 *    時刻を指定した Cancel は、実行中の Goal すべてが対象になる
 *  - status の QoS は、ほかの Publisher と同じ固定値（TRANSIENT_LOCAL ではない）
 *  - 受理時刻は、起動からの経過時間（時刻の同期はしていない）
 *  - 結果は kMaxGoals 個まで保持し、あふれたら古いものから捨てる（時間では捨てない）
 */
#ifndef RCLCPP_ACTION_RCLCPP_ACTION_HPP_
#define RCLCPP_ACTION_RCLCPP_ACTION_HPP_

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#include <mros_z/mros_z.h>

#include "action_msgs/msg/goal_status_array.hpp"
#include "action_msgs/srv/cancel_goal.hpp"
#include "rclcpp/rclcpp.hpp"
#include "rclcpp_action/client.hpp"
#include "rclcpp_action/types.hpp"
#include "unique_identifier_msgs/msg/uuid.hpp"

namespace rclcpp_action {

enum class GoalResponse : int8_t { REJECT = 1, ACCEPT_AND_EXECUTE = 2, ACCEPT_AND_DEFER = 3 };
enum class CancelResponse : int8_t { REJECT = 1, ACCEPT = 2 };

template <typename ActionT>
class Server;

template <typename ActionT>
class ServerGoalHandle {
public:
	using Goal = typename ActionT::Goal;
	using Result = typename ActionT::Result;
	using Feedback = typename ActionT::Feedback;
	using Status = action_msgs::msg::GoalStatus;

	std::shared_ptr<const Goal> get_goal() const { return goal_; }
	const GoalUUID &get_goal_id() const { return id_; }

	bool is_active() const
	{
		return status_ == Status::STATUS_ACCEPTED || status_ == Status::STATUS_EXECUTING ||
		       status_ == Status::STATUS_CANCELING;
	}
	bool is_executing() const { return status_ == Status::STATUS_EXECUTING; }
	/* Cancel を受け付けたら true。実行側は、これを見て canceled() を呼ぶ */
	bool is_canceling() const { return status_ == Status::STATUS_CANCELING; }

	/* ACCEPT_AND_DEFER で受けた Goal の実行を始める */
	void execute()
	{
		auto server = server_.lock();

		if (!server) {
			return;
		}

		typename Server<ActionT>::Lock lock(server->state_);

		if (status_ == Status::STATUS_ACCEPTED) {
			status_ = Status::STATUS_EXECUTING;
			server->publish_status();
		}
	}

	void publish_feedback(std::shared_ptr<Feedback> feedback)
	{
		auto server = server_.lock();

		if (!server || !feedback) {
			return;
		}

		typename Server<ActionT>::Lock lock(server->state_);

		if (is_executing() || is_canceling()) {
			server->publish_feedback(id_, *feedback);
		}
	}

	void succeed(std::shared_ptr<Result> result) { finish(Status::STATUS_SUCCEEDED, result); }
	void abort(std::shared_ptr<Result> result) { finish(Status::STATUS_ABORTED, result); }
	void canceled(std::shared_ptr<Result> result)
	{
		if (!is_canceling()) {
			printk("[WARN] [mros_z]: canceled() ignored; the goal is not canceling\n");
			return;
		}
		finish(Status::STATUS_CANCELED, result);
	}

private:
	friend class Server<ActionT>;

	void finish(int8_t status, const std::shared_ptr<Result> &result)
	{
		auto server = server_.lock();

		if (!server) {
			printk("[WARN] [mros_z]: the goal is already finished\n");
			return;
		}

		typename Server<ActionT>::Lock lock(server->state_);

		if (!is_active()) {
			printk("[WARN] [mros_z]: the goal is already finished\n");
			return;
		}
		status_ = status;
		if (result) {
			result_ = *result;
		}
		server->publish_status();
		server->reply_waiters(*this);
	}

	std::weak_ptr<Server<ActionT>> server_;
	GoalUUID id_{};
	std::shared_ptr<const Goal> goal_;
	int8_t status_ = Status::STATUS_ACCEPTED;
	int32_t stamp_sec_ = 0;
	uint32_t stamp_nanosec_ = 0;
	Result result_{};
	/* get_result の返信を待っている Request */
	std::vector<mros_z_request_t *> waiters_;
};

template <typename ActionT>
class Server : public rclcpp::ServiceBase,
	       public std::enable_shared_from_this<Server<ActionT>> {
public:
	using SharedPtr = std::shared_ptr<Server<ActionT>>;
	using Goal = typename ActionT::Goal;
	using Result = typename ActionT::Result;
	using Feedback = typename ActionT::Feedback;
	using GoalHandle = ServerGoalHandle<ActionT>;
	using Info = mros_z::ActionInfo<ActionT>;
	using GoalCallback =
		std::function<GoalResponse(const GoalUUID &, std::shared_ptr<const Goal>)>;
	using CancelCallback = std::function<CancelResponse(const std::shared_ptr<GoalHandle>)>;
	using AcceptedCallback = std::function<void(const std::shared_ptr<GoalHandle>)>;

	/* 保持する Goal の数（実行中と、結果を残している完了済みの合計） */
	static constexpr std::size_t kMaxGoals = 4;
	/*
	 * 保留する get_result の数。C 層の Request の枠は全体で共有なので、
	 * send_goal と cancel_goal が使う分を残す。
	 */
	static constexpr std::size_t kMaxWaiters =
		CONFIG_MROS_Z_MAX_PENDING_REQUESTS > 2 ? CONFIG_MROS_Z_MAX_PENDING_REQUESTS - 2 : 1;

	Server(GoalCallback on_goal, CancelCallback on_cancel, AcceptedCallback on_accepted)
		: on_goal_(std::move(on_goal)), on_cancel_(std::move(on_cancel)),
		  on_accepted_(std::move(on_accepted))
	{
		k_mutex_init(&mutex_);
		k_mutex_init(&state_);
	}

	Server(const Server &) = delete;
	Server &operator=(const Server &) = delete;

	~Server() override
	{
		for (auto &p : queue_) {
			mros_z_request_release(p.handle);
		}
		for (auto &g : goals_) {
			for (auto *w : g->waiters_) {
				mros_z_request_release(w);
			}
		}
	}

	/* C 層に 3 つの Service と 2 つの Publisher を作る。全部できたら true */
	bool start(const std::string &name)
	{
		const std::string base = name + "/_action/";

		feedback_pub_ = mros_z_create_publisher_raw((base + "feedback").c_str(),
							    Info::feedback_type_name,
							    Info::feedback_type_hash);
		status_pub_ = mros_z_create_publisher_raw(
			(base + "status").c_str(),
			mros_z::Info<action_msgs::msg::GoalStatusArray>::type_name,
			mros_z::Info<action_msgs::msg::GoalStatusArray>::type_hash);
		if (feedback_pub_ == nullptr || status_pub_ == nullptr) {
			return false;
		}
		using Cancel = mros_z::ServiceInfo<action_msgs::srv::CancelGoal>;

		return mros_z_create_service_raw((base + "send_goal").c_str(),
						 Info::send_goal_type_name,
						 Info::send_goal_type_hash, &on_send_goal,
						 this) != nullptr &&
		       mros_z_create_service_raw((base + "cancel_goal").c_str(), Cancel::type_name,
						 Cancel::type_hash, &on_cancel_goal,
						 this) != nullptr &&
		       mros_z_create_service_raw((base + "get_result").c_str(),
						 Info::get_result_type_name,
						 Info::get_result_type_hash, &on_get_result,
						 this) != nullptr;
	}

	void execute_pending() override
	{
		for (;;) {
			Pending p{};

			k_mutex_lock(&mutex_, K_FOREVER);
			if (!queue_.empty()) {
				p = std::move(queue_.front());
				queue_.pop_front();
			}
			k_mutex_unlock(&mutex_);

			if (p.handle == nullptr) {
				return;
			}
			switch (p.kind) {
			case Kind::SendGoal:
				handle_send_goal(p);
				break;
			case Kind::CancelGoal:
				handle_cancel_goal(p);
				break;
			case Kind::GetResult:
				handle_get_result(p);
				break;
			}
		}
	}

private:
	friend class ServerGoalHandle<ActionT>;

	enum class Kind { SendGoal, CancelGoal, GetResult };

	/* Goal の状態のロック（k_mutex は、同じスレッドから重ねて取れる） */
	struct Lock {
		explicit Lock(struct k_mutex &m) : mutex(m) { k_mutex_lock(&mutex, K_FOREVER); }
		~Lock() { k_mutex_unlock(&mutex); }
		Lock(const Lock &) = delete;
		Lock &operator=(const Lock &) = delete;
		struct k_mutex &mutex;
	};

	struct Pending {
		mros_z_request_t *handle = nullptr;
		Kind kind = Kind::SendGoal;
		GoalUUID id{};
		std::shared_ptr<Goal> goal;
		/* CancelGoal の時刻指定 */
		int32_t stamp_sec = 0;
		uint32_t stamp_nanosec = 0;
	};

	/* ---- zenoh の受信スレッド ---- */

	static bool read_uuid(mros_z::cdr::Reader &r, GoalUUID &id)
	{
		unique_identifier_msgs::msg::UUID msg;

		if (!mros_z::cdr::Codec<unique_identifier_msgs::msg::UUID>::read(r, msg)) {
			return false;
		}
		id = msg.uuid;
		return true;
	}

	static void write_uuid(mros_z::cdr::Writer &w, const GoalUUID &id)
	{
		unique_identifier_msgs::msg::UUID msg;

		msg.uuid = id;
		mros_z::cdr::Codec<unique_identifier_msgs::msg::UUID>::write(w, msg);
	}

	void enqueue(Pending p)
	{
		bool full;

		k_mutex_lock(&mutex_, K_FOREVER);
		full = queue_.size() >= CONFIG_MROS_Z_MAX_PENDING_REQUESTS;
		if (!full) {
			queue_.push_back(std::move(p));
		}
		k_mutex_unlock(&mutex_);

		if (full) {
			mros_z_request_release(p.handle);
			return;
		}
		k_sem_give(&rclcpp::detail::wake_sem());
	}

	static void drop_broken(mros_z_request_t *handle)
	{
		printk("[WARN] [mros_z]: dropped an action request that could not be decoded\n");
		mros_z_request_release(handle);
	}

	static void on_send_goal(mros_z_request_t *handle, const uint8_t *data, size_t len,
				 void *arg)
	{
		mros_z::cdr::Reader r(data, len);
		Pending p{handle, Kind::SendGoal, {}, std::make_shared<Goal>()};

		if (!r.ok() || !read_uuid(r, p.id) ||
		    !mros_z::cdr::Codec<Goal>::read(r, *p.goal) || !r.ok()) {
			drop_broken(handle);
			return;
		}
		static_cast<Server *>(arg)->enqueue(std::move(p));
	}

	static void on_cancel_goal(mros_z_request_t *handle, const uint8_t *data, size_t len,
				   void *arg)
	{
		using Request = action_msgs::srv::CancelGoal::Request;
		mros_z::cdr::Reader r(data, len);
		Request req;

		if (!r.ok() || !mros_z::cdr::Codec<Request>::read(r, req) || !r.ok()) {
			drop_broken(handle);
			return;
		}

		Pending p{handle, Kind::CancelGoal, req.goal_info.goal_id.uuid, nullptr};

		p.stamp_sec = req.goal_info.stamp.sec;
		p.stamp_nanosec = req.goal_info.stamp.nanosec;
		static_cast<Server *>(arg)->enqueue(std::move(p));
	}

	static void on_get_result(mros_z_request_t *handle, const uint8_t *data, size_t len,
				  void *arg)
	{
		mros_z::cdr::Reader r(data, len);
		Pending p{handle, Kind::GetResult, {}, nullptr};

		if (!r.ok() || !read_uuid(r, p.id) || !r.ok()) {
			drop_broken(handle);
			return;
		}
		static_cast<Server *>(arg)->enqueue(std::move(p));
	}

	/* ---- spin のスレッド ---- */

	std::shared_ptr<GoalHandle> find(const GoalUUID &id) const
	{
		for (const auto &g : goals_) {
			if (g->id_ == id) {
				return g;
			}
		}
		return nullptr;
	}

	/* 空きがなければ、いちばん古い完了済みの Goal を捨てる。全部実行中なら false */
	bool make_room()
	{
		if (goals_.size() < kMaxGoals) {
			return true;
		}
		for (auto it = goals_.begin(); it != goals_.end(); ++it) {
			if (!(*it)->is_active()) {
				goals_.erase(it);
				return true;
			}
		}
		return false;
	}

	static void respond(mros_z_request_t *handle, const mros_z::cdr::Writer &w)
	{
		int ret = mros_z_service_respond_raw(handle, w.data(), w.size());

		if (ret != 0) {
			printk("[WARN] [mros_z]: action response failed: %d\n", ret);
		}
	}

	void handle_send_goal(const Pending &p)
	{
		GoalResponse decision = GoalResponse::REJECT;

		bool room;

		{
			Lock lock(state_);

			room = !find(p.id) && make_room();
		}
		if (room) {
			decision = on_goal_(p.id, p.goal);
		}

		const bool accepted = decision != GoalResponse::REJECT;
		std::shared_ptr<GoalHandle> goal;

		if (accepted) {
			const int64_t now = k_uptime_get();

			goal = std::make_shared<GoalHandle>();
			goal->server_ = this->weak_from_this();
			goal->id_ = p.id;
			goal->goal_ = p.goal;
			goal->stamp_sec_ = static_cast<int32_t>(now / 1000);
			goal->stamp_nanosec_ = static_cast<uint32_t>(now % 1000) * 1000000U;
			if (decision == GoalResponse::ACCEPT_AND_EXECUTE) {
				goal->status_ = GoalHandle::Status::STATUS_EXECUTING;
			}
			Lock lock(state_);

			goals_.push_back(goal);
		}

		/* SendGoal_Response: bool accepted、builtin_interfaces/Time stamp */
		mros_z::cdr::Writer w;

		mros_z::cdr::Codec<bool>::write(w, accepted);
		mros_z::cdr::Codec<int32_t>::write(w, accepted ? goal->stamp_sec_ : 0);
		mros_z::cdr::Codec<uint32_t>::write(w, accepted ? goal->stamp_nanosec_ : 0U);
		respond(p.handle, w);

		if (accepted) {
			publish_status();
			on_accepted_(goal);
		}
	}

	static int64_t to_nanosec(int32_t sec, uint32_t nanosec)
	{
		return static_cast<int64_t>(sec) * 1000000000LL + nanosec;
	}

	static action_msgs::msg::GoalInfo goal_info(const GoalHandle &g)
	{
		action_msgs::msg::GoalInfo info;

		info.goal_id.uuid = g.id_;
		info.stamp.sec = g.stamp_sec_;
		info.stamp.nanosec = g.stamp_nanosec_;
		return info;
	}

	static bool is_cancelable(const GoalHandle &g)
	{
		return g.status_ == GoalHandle::Status::STATUS_ACCEPTED ||
		       g.status_ == GoalHandle::Status::STATUS_EXECUTING;
	}

	/*
	 * 対象の選び方と返却コードは、rcl_action と rclcpp_action に合わせる。
	 *   ID あり・時刻 0   : その Goal だけ
	 *   ID 0   ・時刻 0   : すべて
	 *   時刻あり          : その時刻以前に受理した Goal と、ID が一致する Goal
	 */
	void handle_cancel_goal(const Pending &p)
	{
		using Response = action_msgs::srv::CancelGoal::Response;
		const GoalUUID zero{};
		const int64_t stamp = to_nanosec(p.stamp_sec, p.stamp_nanosec);
		std::vector<std::shared_ptr<GoalHandle>> targets;
		Response res;

		res.return_code = Response::ERROR_NONE;
		k_mutex_lock(&state_, K_FOREVER);
		if (p.id != zero && stamp == 0) {
			auto goal = find(p.id);

			if (!goal) {
				res.return_code = Response::ERROR_UNKNOWN_GOAL_ID;
			} else if (!is_cancelable(*goal)) {
				res.return_code = Response::ERROR_GOAL_TERMINATED;
			} else {
				targets.push_back(goal);
			}
		} else {
			const int64_t limit = (p.id == zero && stamp == 0) ? INT64_MAX : stamp;

			for (const auto &g : goals_) {
				if (is_cancelable(*g) &&
				    (to_nanosec(g->stamp_sec_, g->stamp_nanosec_) <= limit ||
				     g->id_ == p.id)) {
					targets.push_back(g);
				}
			}
		}

		k_mutex_unlock(&state_);

		for (const auto &g : targets) {
			const bool accept = on_cancel_(g) == CancelResponse::ACCEPT;
			Lock lock(state_);

			/* コールバックの間に Goal が終わった場合は、Cancel 中にしない */
			if (accept && is_cancelable(*g)) {
				g->status_ = GoalHandle::Status::STATUS_CANCELING;
				res.goals_canceling.push_back(goal_info(*g));
			}
		}
		if (!targets.empty() && res.goals_canceling.empty()) {
			res.return_code = Response::ERROR_REJECTED;
		}
		if (!res.goals_canceling.empty()) {
			publish_status();
		}

		mros_z::cdr::Writer w;

		mros_z::cdr::Codec<Response>::write(w, res);
		respond(p.handle, w);
	}

	/* GetResult_Response: int8 status、Result result */
	static void send_result(mros_z_request_t *handle, int8_t status, const Result &result)
	{
		mros_z::cdr::Writer w;

		mros_z::cdr::Codec<int8_t>::write(w, status);
		mros_z::cdr::Codec<Result>::write(w, result);
		respond(handle, w);
	}

	std::size_t waiter_count() const
	{
		std::size_t n = 0;

		for (const auto &g : goals_) {
			n += g->waiters_.size();
		}
		return n;
	}

	void handle_get_result(const Pending &p)
	{
		/* 「実行中なら待たせる」の判定中に、別のスレッドで Goal が終わらないようにする */
		Lock lock(state_);
		auto goal = find(p.id);

		if (!goal) {
			send_result(p.handle, GoalHandle::Status::STATUS_UNKNOWN, Result{});
		} else if (!goal->is_active()) {
			send_result(p.handle, goal->status_, goal->result_);
		} else if (waiter_count() < kMaxWaiters) {
			goal->waiters_.push_back(p.handle);
		} else {
			printk("[WARN] [mros_z]: too many get_result requests; dropped\n");
			mros_z_request_release(p.handle);
		}
	}

	void reply_waiters(GoalHandle &goal)
	{
		for (auto *w : goal.waiters_) {
			send_result(w, goal.status_, goal.result_);
		}
		goal.waiters_.clear();
	}

	void publish_status()
	{
		Lock lock(state_);
		action_msgs::msg::GoalStatusArray array;

		for (const auto &g : goals_) {
			action_msgs::msg::GoalStatus s;

			s.goal_info = goal_info(*g);
			s.status = g->status_;
			array.status_list.push_back(s);
		}

		mros_z::cdr::Writer w;

		mros_z::cdr::Codec<action_msgs::msg::GoalStatusArray>::write(w, array);
		publish(status_pub_, w);
	}

	/* FeedbackMessage: UUID goal_id、Feedback feedback */
	void publish_feedback(const GoalUUID &id, const Feedback &feedback)
	{
		mros_z::cdr::Writer w;

		write_uuid(w, id);
		mros_z::cdr::Codec<Feedback>::write(w, feedback);
		publish(feedback_pub_, w);
	}

	static void publish(mros_z_publisher_t *pub, const mros_z::cdr::Writer &w)
	{
		int ret = mros_z_publish_raw(pub, w.data(), w.size());

		if (ret != 0) {
			printk("[WARN] [mros_z]: action publish failed: %d\n", ret);
		}
	}

	GoalCallback on_goal_;
	CancelCallback on_cancel_;
	AcceptedCallback on_accepted_;
	mros_z_publisher_t *feedback_pub_ = nullptr;
	mros_z_publisher_t *status_pub_ = nullptr;
	struct k_mutex mutex_; /* queue_ 用 */
	std::deque<Pending> queue_;
	struct k_mutex state_; /* goals_ と、その中の状態 */
	std::vector<std::shared_ptr<GoalHandle>> goals_;
};

/*
 * rclcpp_action::create_server<ActionT>(this, "name", handle_goal, handle_cancel, handle_accepted)
 * node は rclcpp::Node のポインタか shared_ptr。失敗時は nullptr（例外は使わない）。
 */
template <typename ActionT, typename NodeT>
typename Server<ActionT>::SharedPtr
create_server(NodeT &&node, const std::string &name,
	      typename Server<ActionT>::GoalCallback handle_goal,
	      typename Server<ActionT>::CancelCallback handle_cancel,
	      typename Server<ActionT>::AcceptedCallback handle_accepted)
{
	static_assert(mros_z::feature::enabled<ActionT>(mros_z::feature::service),
		      "mros-z: CONFIG_MROS_Z_SERVICE=y が必要です（prj.conf）");
	static_assert(mros_z::feature::enabled<ActionT>(mros_z::feature::publisher),
		      "mros-z: CONFIG_MROS_Z_PUBLISHER=y が必要です（prj.conf）");
	auto server = std::make_shared<Server<ActionT>>(
		std::move(handle_goal), std::move(handle_cancel), std::move(handle_accepted));
	const bool ok = server->start(name);

	/*
	 * 途中で失敗しても、作れた Service は C 層に残り、server を指し続ける。
	 * そのため、失敗時もノードに持たせて、解放しない。
	 */
	node->add_waitable(server);
	return ok ? server : nullptr;
}

/*
 * rclcpp の 4 つの node interface を渡す形（公式サンプル member_functions.cpp の書き方、#30）。
 * mros-z では、どれもノード自身なので、waitables だけを使う。
 */
template <typename ActionT, typename BaseT, typename ClockT, typename LoggingT, typename WaitablesT>
typename Server<ActionT>::SharedPtr
create_server(BaseT &&, ClockT &&, LoggingT &&, WaitablesT &&waitables, const std::string &name,
	      typename Server<ActionT>::GoalCallback handle_goal,
	      typename Server<ActionT>::CancelCallback handle_cancel,
	      typename Server<ActionT>::AcceptedCallback handle_accepted)
{
	return create_server<ActionT>(std::forward<WaitablesT>(waitables), name,
				      std::move(handle_goal), std::move(handle_cancel),
				      std::move(handle_accepted));
}

} // namespace rclcpp_action

#endif /* RCLCPP_ACTION_RCLCPP_ACTION_HPP_ */
