#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <stdexcept>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace common {
using Json = nlohmann::json;

inline void require_ipv4(const std::string& address) {
    if (address == "localhost") {
        return;
    }
    std::size_t start = 0;
    for (int part = 0; part < 4; ++part) {
        const auto end = address.find('.', start);
        const auto length = (end == std::string::npos ? address.size() : end) - start;
        if (length == 0 || length > 3 || (length > 1 && address[start] == '0') ||
            (part < 3 && end == std::string::npos) || (part == 3 && end != std::string::npos)) {
            throw std::runtime_error("address must be an IPv4 literal or localhost");
        }
        int number = 0;
        for (std::size_t index = start; index < start + length; ++index) {
            const auto ch = address[index];
            if (ch < '0' || ch > '9') {
                throw std::runtime_error("address must be an IPv4 literal or localhost");
            }
            number = number * 10 + ch - '0';
        }
        if (number > 255) {
            throw std::runtime_error("IPv4 octet exceeds 255");
        }
        start += length + 1;
    }
}

inline void keys(const Json& value, std::initializer_list<std::string_view> allowed,
                 const std::string& context) {
    if (!value.is_object()) {
        throw std::runtime_error(context + " must be an object");
    }
    for (auto it = value.begin(); it != value.end(); ++it) {
        if (std::find(allowed.begin(), allowed.end(), it.key()) == allowed.end()) {
            throw std::runtime_error(context + ": unknown field " + it.key());
        }
    }
}

inline std::uint64_t integer(const Json& object, const char* key,
                             std::uint64_t minimum, std::uint64_t maximum) {
    const auto& value = object.at(key);
    if (!value.is_number_integer() ||
        (!value.is_number_unsigned() && value.get<std::int64_t>() < 0)) {
        throw std::runtime_error(std::string(key) + " requires a nonnegative integer");
    }
    const auto number = value.get<std::uint64_t>();
    if (number < minimum || number > maximum) {
        throw std::runtime_error(std::string(key) + " outside allowed range");
    }
    return number;
}

inline double number(const Json& object, const char* key) {
    const auto& value = object.at(key);
    if (!value.is_number() || !std::isfinite(value.get<double>())) {
        throw std::runtime_error(std::string(key) + " requires a finite number");
    }
    return value.get<double>();
}

inline std::string text(const Json& object, const char* key, std::size_t limit = 128) {
    const auto& value = object.at(key);
    if (!value.is_string() || value.get_ref<const std::string&>().empty() ||
        value.get_ref<const std::string&>().size() > limit) {
        throw std::runtime_error(std::string(key) + " requires a bounded nonempty string");
    }
    return value.get<std::string>();
}
}  // namespace common
