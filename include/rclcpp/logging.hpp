/* rclcpp 互換: Logger と RCLCPP_INFO/WARN/ERROR (#13 B)。出力は printk */
#ifndef RCLCPP_LOGGING_HPP_
#define RCLCPP_LOGGING_HPP_

#include <string>

#include <zephyr/sys/printk.h>

namespace rclcpp {

class Logger {
public:
	explicit Logger(std::string name) : name_(std::move(name)) {}

	const char *get_name() const { return name_.c_str(); }

private:
	std::string name_;
};

inline Logger get_logger(const std::string &name) { return Logger(name); }

} // namespace rclcpp

#define RCLCPP_INFO(logger, fmt, ...) \
	printk("[INFO] [%s]: " fmt "\n", (logger).get_name(), ##__VA_ARGS__)
#define RCLCPP_WARN(logger, fmt, ...) \
	printk("[WARN] [%s]: " fmt "\n", (logger).get_name(), ##__VA_ARGS__)
#define RCLCPP_ERROR(logger, fmt, ...) \
	printk("[ERROR] [%s]: " fmt "\n", (logger).get_name(), ##__VA_ARGS__)

#endif /* RCLCPP_LOGGING_HPP_ */
