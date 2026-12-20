/*
 * rclcpp 互換: Client<ServiceT>
 *
 * ROS 2 チュートリアルの add_two_ints_client と同じ使い方。
 *
 *   auto client = node->create_client<AddTwoInts>("add_two_ints");
 *   while (!client->wait_for_service(1s)) { ... }
 *   auto result = client->async_send_request(request);
 *   if (rclcpp::spin_until_future_complete(node, result) == rclcpp::FutureReturnCode::SUCCESS) {
 *       result.get()->sum;
 *   }
 *
 * Response は zenoh の受信スレッドでキューに積み、spin のスレッドで変換して future を完了させる。
 * future と Client は、spin のスレッド（コールバックの中を含む）から使うこと。
 *
 * ROS 2 との違い: 返す future は std::future ではない（get は待たない）。
 * Response がないまま終わった呼び出し（Server がいない、10 秒の時間切れ）は、failed() が true になる。
 */
#ifndef RCLCPP_CLIENT_HPP_
#define RCLCPP_CLIENT_HPP_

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
#include <zephyr/sys/printk.h>

#include "rclcpp/detail/context.hpp"
#include "rclcpp/detail/service_traits.hpp"
#include "rclcpp/detail/wake.hpp"
#include "rclcpp/service.hpp"

namespace rclcpp {

template <typename ResponseT>
class ResponseFuture {
public:
	struct State {
		std::shared_ptr<ResponseT> response;
		bool done = false;
	};

	ResponseFuture() = default;
	explicit ResponseFuture(std::shared_ptr<State> state) : state_(std::move(state)) {}

	bool valid() const { return state_ != nullptr; }
	/* Response を受け取った */
	bool is_ready() const { return state_ && state_->response != nullptr; }
	/* Response がないまま終わった */
	bool failed() const { return state_ && state_->done && !state_->response; }
	/* is_ready() になる前と、失敗したときは nullptr */
	std::shared_ptr<ResponseT> get() const { return state_ ? state_->response : nullptr; }

private:
	std::shared_ptr<State> state_;
};

template <typename ServiceT>
class Client : public ServiceBase {
public:
	using SharedPtr = std::shared_ptr<Client<ServiceT>>;
	using Traits = detail::ServiceTraits<ServiceT>;
	using Request = typename Traits::Request;
	using Response = typename Traits::Response;
	using SharedRequest = std::shared_ptr<Request>;
	using SharedResponse = std::shared_ptr<Response>;
	using SharedFuture = ResponseFuture<Response>;
	using CallbackType = std::function<void(SharedFuture)>;

	/* 失敗時は nullptr（例外は使わない） */
	static SharedPtr create(const std::string &name)
	{
		static_assert(mros_z::feature::enabled<ServiceT>(mros_z::feature::client),
			      "mros-z: CONFIG_MROS_Z_CLIENT=y が必要です（prj.conf）");
		SharedPtr client(new Client<ServiceT>());
		client->handle_ = mros_z_create_client_raw(name.c_str(), Traits::Info::type_name,
							   Traits::Info::type_hash, &on_response,
							   client.get());
		if (client->handle_ == nullptr) {
			return nullptr;
		}
		return client;
	}

	Client(const Client &) = delete;
	Client &operator=(const Client &) = delete;

	bool service_is_ready() const
	{
		return mros_z_client_server_is_ready(handle_, 0) == 1;
	}

	/* Server が見つかるまで、最長 timeout 待つ。負（既定）なら見つかるまで待つ */
	template <typename RepT = int64_t, typename PeriodT = std::milli>
	bool wait_for_service(std::chrono::duration<RepT, PeriodT> timeout =
				      std::chrono::duration<RepT, PeriodT>(-1))
	{
		const bool infinite = timeout.count() < 0;
		int64_t remaining =
			std::chrono::duration_cast<std::chrono::milliseconds>(timeout).count();

		while (detail::ok_flag()) {
			const int64_t start = k_uptime_get();
			const int64_t probe =
				infinite ? kProbeMs
					 : std::max<int64_t>(std::min<int64_t>(remaining, kProbeMs), 0);

			if (mros_z_client_server_is_ready(handle_,
							  static_cast<uint32_t>(probe)) == 1) {
				return true;
			}
			if (!infinite &&
			    remaining - (k_uptime_get() - start) <= 0) {
				return false;
			}
			k_sleep(K_MSEC(kRetryMs));
			remaining -= std::max<int64_t>(k_uptime_get() - start, kRetryMs);
			if (!infinite && remaining <= 0) {
				return false;
			}
		}
		return false;
	}

	/* callback は、Response を受け取ったときに spin の中で呼ぶ（失敗したときは呼ばない） */
	SharedFuture async_send_request(SharedRequest request, CallbackType callback = nullptr)
	{
		auto state = std::make_shared<typename SharedFuture::State>();
		const int64_t seq = next_seq_++;
		mros_z::cdr::Writer w;

		mros_z::cdr::Codec<Request>::write(w, *request);
		/* 返事は送信の直後に別のスレッドから届くことがあるので、先に登録する */
		k_mutex_lock(&mutex_, K_FOREVER);
		pending_[seq] = Pending{state, std::move(callback)};
		k_mutex_unlock(&mutex_);

		const int ret = mros_z_client_call_raw(handle_, seq, w.data(), w.size(), 0);

		if (ret != 0) {
			printk("[WARN] [mros_z]: service call failed: %d\n", ret);
			k_mutex_lock(&mutex_, K_FOREVER);
			pending_.erase(seq);
			k_mutex_unlock(&mutex_);
			state->done = true;
		}
		return SharedFuture(state);
	}

	void execute_pending() override
	{
		for (;;) {
			Reply reply;
			Pending pending;
			bool found = false;
			bool known = false;

			k_mutex_lock(&mutex_, K_FOREVER);
			if (!replies_.empty()) {
				reply = std::move(replies_.front());
				replies_.pop_front();
				found = true;

				auto it = pending_.find(reply.seq);

				if (it != pending_.end()) {
					pending = std::move(it->second);
					pending_.erase(it);
					known = true;
				}
			}
			k_mutex_unlock(&mutex_);

			if (!found) {
				return;
			}
			if (!known) {
				continue;
			}
			pending.state->response = decode(reply.cdr);
			pending.state->done = true;
			if (!pending.state->response) {
				printk("[WARN] [mros_z]: no response to a service call\n");
			} else if (pending.callback) {
				pending.callback(SharedFuture(pending.state));
			}
		}
	}

private:
	static constexpr int64_t kProbeMs = 500;
	static constexpr int64_t kRetryMs = 100;

	struct Pending {
		std::shared_ptr<typename SharedFuture::State> state;
		CallbackType callback;
	};

	struct Reply {
		int64_t seq = 0;
		std::vector<uint8_t> cdr; /* 空なら、Response なし */
	};

	Client() { k_mutex_init(&mutex_); }

	/* zenoh のスレッドから呼ばれる。ここではキューに積むだけ */
	static void on_response(int64_t seq, const uint8_t *data, size_t len, void *arg)
	{
		auto *self = static_cast<Client<ServiceT> *>(arg);
		Reply reply;

		reply.seq = seq;
		if (data != nullptr) {
			reply.cdr.assign(data, data + len);
		}
		k_mutex_lock(&self->mutex_, K_FOREVER);
		self->replies_.push_back(std::move(reply));
		k_mutex_unlock(&self->mutex_);

		k_sem_give(&detail::wake_sem());
	}

	/* 空や、壊れたデータなら nullptr */
	static SharedResponse decode(const std::vector<uint8_t> &cdr)
	{
		if (cdr.empty()) {
			return nullptr;
		}
		mros_z::cdr::Reader r(cdr.data(), cdr.size());

		if (!r.ok()) {
			return nullptr;
		}
		auto response = std::make_shared<Response>();

		if (!mros_z::cdr::Codec<Response>::read(r, *response) || !r.ok()) {
			return nullptr;
		}
		return response;
	}

	mros_z_client_t *handle_ = nullptr;
	int64_t next_seq_ = 1;
	struct k_mutex mutex_; /* pending_ と replies_ */
	std::map<int64_t, Pending> pending_;
	std::deque<Reply> replies_;
};

} // namespace rclcpp

#endif /* RCLCPP_CLIENT_HPP_ */
