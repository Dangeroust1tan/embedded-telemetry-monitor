#pragma once
#include <chrono>
#include <string>
#include <string_view>

namespace common {
std::string utc_timestamp(
    std::chrono::system_clock::time_point at = std::chrono::system_clock::now());
bool valid_utc_timestamp(std::string_view value);
}  // namespace common
