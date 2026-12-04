#include "common/time.hpp"

#include <array>
#include <ctime>
#include <iomanip>
#include <locale>
#include <sstream>
#include <stdexcept>

namespace common {
namespace {
int decimal(std::string_view text, std::size_t offset, std::size_t count) {
    int value = 0;
    for (std::size_t index = offset; index < offset + count; ++index) {
        if (text[index] < '0' || text[index] > '9') {
            return -1;
        }
        value = value * 10 + text[index] - '0';
    }
    return value;
}
}  // namespace

bool valid_utc_timestamp(std::string_view value) {
    if (value.size() != 24 || value[4] != '-' || value[7] != '-' || value[10] != 'T' ||
        value[13] != ':' || value[16] != ':' || value[19] != '.' || value[23] != 'Z') {
        return false;
    }
    const int year = decimal(value, 0, 4);
    const int month = decimal(value, 5, 2);
    const int day = decimal(value, 8, 2);
    const int hour = decimal(value, 11, 2);
    const int minute = decimal(value, 14, 2);
    const int second = decimal(value, 17, 2);
    const int millis = decimal(value, 20, 3);
    if (year < 1 || month < 1 || month > 12 || day < 1 || hour < 0 || hour > 23 || minute < 0 ||
        minute > 59 || second < 0 || second > 59 || millis < 0) {
        return false;
    }
    constexpr std::array days{31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const bool leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
    const int maximum = days[static_cast<std::size_t>(month - 1)] + (month == 2 && leap ? 1 : 0);
    return day <= maximum;
}

std::string utc_timestamp(std::chrono::system_clock::time_point at) {
    const auto whole = std::chrono::floor<std::chrono::seconds>(at);
    const auto millis = std::chrono::duration_cast<std::chrono::milliseconds>(at - whole);
    const auto seconds = std::chrono::system_clock::to_time_t(whole);
    std::tm utc{};
#ifdef _WIN32
    if (gmtime_s(&utc, &seconds) != 0) {
#else
    if (gmtime_r(&seconds, &utc) == nullptr) {
#endif
        throw std::runtime_error("could not convert timestamp to UTC");
    }
    std::ostringstream output;
    output.imbue(std::locale::classic());
    output << std::put_time(&utc, "%Y-%m-%dT%H:%M:%S") << '.' << std::setw(3) << std::setfill('0')
           << millis.count() << 'Z';
    return output.str();
}

}  // namespace common
