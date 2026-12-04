#pragma once
#include <chrono>
#include <string>

namespace common {
std::string utc_timestamp(std::chrono::system_clock::time_point at = std::chrono::system_clock::now());
}
