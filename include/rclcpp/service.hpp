/*
 * rclcpp 互換: Service<ServiceT> (#11)
 *
 * Request は zenoh の受信スレッドで受け取ってキューに積み、コールバックは
 * spin / spin_some を呼んだスレッドで実行する（Subscription と同じ）。
 * コールバックが戻ったら、Response を CDR にして返信する。
 */
#ifndef RCLCPP_SERVICE_HPP_
#define RCLCPP_SERVICE_HPP_

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>

#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#include "rclcpp/detail/service_traits.hpp"
#include "rclcpp/detail/wake.hpp"

namespace rclcpp {

class ServiceBase {
public:
	virtual ~ServiceBase() = default;

	/* 溜まっている Request を全部取り出して、コールバックを呼び、返信する */
	virtual void execute_pending() = 0;
};

template <typename ServiceT>
class Service : public ServiceBase {
public:
	using SharedPtr = std::shared_ptr<Service<ServiceT>>;
	using Traits = detail::ServiceTraits<ServiceT>;
	using Request = typename Traits::Request;
	using Response = typename Traits::Response;
	using Callback = std::function<void(const std::shared_ptr<Request>,
					    std::shared_ptr<Response>)>;

	/* 失敗時は nullptr（例外は使わない） */
	static SharedPtr create(const std::string &name, Callback callback)
	{
		SharedPtr svc(new Service<ServiceT>(std::move(callback)));
		void *handle = Traits::create_service(name.c_str(), &on_request, svc.get());

		if (handle == nullptr) {
			return nullptr;
		}
		svc->handle_ = handle;
		return svc;
	}

	Service(const Service &) = delete;
	Service &operator=(const Service &) = delete;

	~Service() override
	{
		/* 返信していない Request を解放する */
		for (auto &p : queue_) {
			mros_z_request_release(p.handle);
		}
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

			auto response = std::make_shared<Response>();

			callback_(p.request, response);

			int ret = Traits::respond(p.handle, *response);

			if (ret != 0) {
				printk("[WARN] [mros_z]: service response failed: %d\n", ret);
			}
		}
	}

private:
	/* 受信済みで、まだコールバックを呼んでいない Request の数の上限 */
	static constexpr std::size_t kQueueDepth = CONFIG_MROS_Z_MAX_PENDING_REQUESTS;

	struct Pending {
		mros_z_request_t *handle = nullptr;
		std::shared_ptr<Request> request;
	};

	explicit Service(Callback callback) : callback_(std::move(callback))
	{
		k_mutex_init(&mutex_);
	}

	/* zenoh の受信スレッドから呼ばれる。ここではキューに積むだけ */
	static void on_request(mros_z_request_t *handle, const uint8_t *data, size_t len, void *arg)
	{
		auto *self = static_cast<Service<ServiceT> *>(arg);
		auto request = Traits::request_from_raw(data, len);

		if (!request) {
			printk("[WARN] [mros_z]: dropped a request that could not be decoded\n");
			mros_z_request_release(handle);
			return;
		}

		k_mutex_lock(&self->mutex_, K_FOREVER);
		if (self->queue_.size() >= kQueueDepth) {
			/* 古い Request は返信しない（クライアントはタイムアウトする） */
			mros_z_request_release(self->queue_.front().handle);
			self->queue_.pop_front();
		}
		self->queue_.push_back(Pending{handle, std::move(request)});
		k_mutex_unlock(&self->mutex_);

		k_sem_give(&detail::wake_sem());
	}

	void *handle_ = nullptr;
	Callback callback_;
	struct k_mutex mutex_;
	std::deque<Pending> queue_;
};

} // namespace rclcpp

#endif /* RCLCPP_SERVICE_HPP_ */
