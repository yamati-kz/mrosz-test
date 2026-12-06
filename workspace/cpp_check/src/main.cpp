/*
 * cpp_check: C++17 の土台の確認 (#13 Issue A)
 * std::string / std::shared_ptr / std::function / std::chrono / std::vector が
 * H743 上で動くこと、およびそのときの Flash / RAM を調べる。
 */
#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

namespace {

struct Message {
	std::string data;
};

class Node {
public:
	using Callback = std::function<void(const std::shared_ptr<Message> &)>;

	void add_callback(Callback cb) { callbacks_.push_back(std::move(cb)); }

	void deliver(const std::string &text)
	{
		auto msg = std::make_shared<Message>();

		msg->data = text;
		for (auto &cb : callbacks_) {
			cb(msg);
		}
	}

private:
	std::vector<Callback> callbacks_;
};

} // namespace

int main(void)
{
	using namespace std::chrono_literals;

	Node node;
	int count = 0;

	node.add_callback([&count](const std::shared_ptr<Message> &m) {
		printk("callback: %s (use_count=%ld)\n", m->data.c_str(), m.use_count());
		count++;
	});

	for (int i = 0; i < 3; i++) {
		node.deliver(std::string("Hello C++17: ") + std::to_string(i));
	}

	const auto period = 1000ms;

	/* 起動直後の出力を見逃さないよう、結果を 1 秒ごとに出し続ける */
	for (;;) {
		printk("cpp_check: %s, count=%d, period=%lld ms\n",
		       (count == 3) ? "OK" : "NG", count,
		       static_cast<long long>(period.count()));
		k_sleep(K_MSEC(period.count()));
	}

	return 0;
}
