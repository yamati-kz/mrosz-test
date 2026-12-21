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
#include "mros_z/features.hpp"

namespace rclcpp {

class ServiceBase {
public:
	virtual ~ServiceBase() = default;

	/* 溜まっている Request を全部取り出して、コールバックを呼び、返信する */
	virtual void execute_pending() = 0;
};

/*
 * 型に依存しない部分（キュー、mutex、受信、spin での実行）。Service<ServiceT> ごとに
 * 同じコードができないように、ここにまとめる（パラメータは 6 種類の Service を使う）。
 * 型に依存する処理は、変換（decode）と、コールバックの呼び出しと返信（invoke）の 2 つだけ。
 */
class ServiceCore : public ServiceBase {
public:
	ServiceCore(const ServiceCore &) = delete;
	ServiceCore &operator=(const ServiceCore &) = delete;

	~ServiceCore() override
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

			int ret = invoke_(this, p.handle, p.request);

			if (ret != 0) {
				printk("[WARN] [mros_z]: service response failed: %d\n", ret);
			}
		}
	}

protected:
	/* 変換に失敗したら nullptr */
	using DecodeFn = std::shared_ptr<void> (*)(const uint8_t *data, size_t len);
	/* コールバックを呼んで返信する。戻り値は返信の結果 */
	using InvokeFn = int (*)(ServiceCore *self, mros_z_request_t *handle,
				 const std::shared_ptr<void> &request);

	ServiceCore(DecodeFn decode, InvokeFn invoke) : decode_(decode), invoke_(invoke)
	{
		k_mutex_init(&mutex_);
	}

	/* zenoh の受信スレッドから呼ばれる。ここではキューに積むだけ。arg は ServiceCore * */
	static void on_request(mros_z_request_t *handle, const uint8_t *data, size_t len, void *arg)
	{
		auto *self = static_cast<ServiceCore *>(arg);
		auto request = self->decode_(data, len);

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

private:
	/* 受信済みで、まだコールバックを呼んでいない Request の数の上限 */
	static constexpr std::size_t kQueueDepth = CONFIG_MROS_Z_MAX_PENDING_REQUESTS;

	struct Pending {
		mros_z_request_t *handle = nullptr;
		std::shared_ptr<void> request;
	};

	DecodeFn decode_;
	InvokeFn invoke_;
	struct k_mutex mutex_;
	std::deque<Pending> queue_;
};

template <typename ServiceT>
class Service : public ServiceCore {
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
		static_assert(mros_z::feature::enabled<ServiceT>(mros_z::feature::service),
			      "mros-z: CONFIG_MROS_Z_SERVICE=y が必要です（prj.conf）");
		SharedPtr svc(new Service<ServiceT>(std::move(callback)));
		void *handle = Traits::create_service(name.c_str(), &ServiceCore::on_request,
						      static_cast<ServiceCore *>(svc.get()));

		if (handle == nullptr) {
			return nullptr;
		}
		svc->handle_ = handle;
		return svc;
	}

private:
	explicit Service(Callback callback)
		: ServiceCore(&decode, &invoke), callback_(std::move(callback))
	{
	}

	static std::shared_ptr<void> decode(const uint8_t *data, size_t len)
	{
		return Traits::request_from_raw(data, len);
	}

	static int invoke(ServiceCore *core, mros_z_request_t *handle,
			  const std::shared_ptr<void> &request)
	{
		auto *self = static_cast<Service<ServiceT> *>(core);
		auto response = std::make_shared<Response>();

		self->callback_(std::static_pointer_cast<Request>(request), response);
		return Traits::respond(handle, *response);
	}

	Callback callback_;
};

} // namespace rclcpp

#endif /* RCLCPP_SERVICE_HPP_ */
