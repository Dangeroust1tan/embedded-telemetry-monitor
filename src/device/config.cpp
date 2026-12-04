#include "device/config.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <initializer_list>
#include <limits>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string_view>

namespace device {
namespace {

using nlohmann::json;

const json& field(const json& object, const char* key, std::string_view path) {
    if (!object.contains(key)) {
        throw std::runtime_error(std::string(path) + key + " is required");
    }
    return object.at(key);
}

void require_keys(const json& object, std::initializer_list<std::string_view> keys,
                  const std::string& path) {
    if (!object.is_object()) {
        throw std::runtime_error(path + " must be a JSON object");
    }
    for (auto it = object.begin(); it != object.end(); ++it) {
        if (std::find(keys.begin(), keys.end(), it.key()) == keys.end()) {
            throw std::runtime_error(path + "." + it.key() + " is an unknown field");
        }
    }
}

std::uint64_t read_integer(const json& value, const char* key, std::uint64_t minimum,
                           std::uint64_t maximum) {
    if (!value.is_number_integer() ||
        (!value.is_number_unsigned() && value.get<std::int64_t>() < 0)) {
        throw std::runtime_error(std::string(key) + " must be a nonnegative integer");
    }
    const auto number = value.get<std::uint64_t>();
    if (number < minimum || number > maximum) {
        throw std::runtime_error(std::string(key) + " must be in [" + std::to_string(minimum) +
                                 ", " + std::to_string(maximum) + "]");
    }
    return number;
}

bool valid_id_character(char ch) {
    return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') ||
           ch == '_' || ch == '-';
}

std::string read_device_id(const json& value) {
    const char* error =
        "device_id must contain 1 to 64 ASCII letters, digits, underscores, or hyphens";
    if (!value.is_string()) {
        throw std::runtime_error(error);
    }
    auto id = value.get<std::string>();
    if (id.empty() || id.size() > 64) {
        throw std::runtime_error(error);
    }
    for (const char ch : id) {
        if (!valid_id_character(ch)) {
            throw std::runtime_error(error);
        }
    }
    return id;
}

double read_number(const json& object, const char* key, const std::string& path) {
    const auto& value = field(object, key, path + ".");
    if (!value.is_number() || !std::isfinite(value.get<double>())) {
        throw std::runtime_error(path + "." + key + " must be a finite number");
    }
    return value.get<double>();
}

SensorModel read_sensor(const json& sensors, const char* key, double lower_limit,
                        double upper_limit) {
    const auto& value = field(sensors, key, "sensors.");
    const auto path = std::string("sensors.") + key;
    require_keys(value, {"minimum", "nominal", "maximum", "jitter"}, path);
    SensorModel model{
        read_number(value, "minimum", path),
        read_number(value, "nominal", path),
        read_number(value, "maximum", path),
        read_number(value, "jitter", path),
    };
    if (model.minimum < lower_limit || model.maximum > upper_limit ||
        model.minimum >= model.maximum || model.nominal < model.minimum ||
        model.nominal > model.maximum) {
        throw std::runtime_error(path +
                                 " requires minimum < maximum and minimum <= nominal <= "
                                 "maximum within [" +
                                 std::to_string(lower_limit) + ", " + std::to_string(upper_limit) +
                                 "]");
    }
    if (model.jitter < 0.0 || model.jitter > model.maximum - model.minimum) {
        throw std::runtime_error(path + ".jitter must be between zero and the sensor range");
    }
    return model;
}

}  // namespace

Config parse_config(std::istream& input) {
    json root;
    try {
        root = json::parse(input);
    } catch (const json::exception& error) {
        throw std::runtime_error(std::string("invalid JSON: ") + error.what());
    }
    require_keys(root, {"device_id", "sample_interval_ms", "seed", "sensors", "network", "faults"},
                 "config");
    const auto id = read_device_id(field(root, "device_id", ""));
    const auto interval =
        read_integer(field(root, "sample_interval_ms", ""), "sample_interval_ms", 1, 60000);
    const auto seed =
        read_integer(field(root, "seed", ""), "seed", 0, std::numeric_limits<std::uint32_t>::max());
    const auto& sensors = field(root, "sensors", "");
    require_keys(sensors,
                 {"temperature_c", "voltage_v", "current_a", "cpu_percent", "memory_percent"},
                 "sensors");

    Config result{
        id,
        std::chrono::milliseconds(static_cast<std::chrono::milliseconds::rep>(interval)),
        static_cast<std::uint32_t>(seed),
        {
            read_sensor(sensors, "temperature_c", -100.0, 300.0),
            read_sensor(sensors, "voltage_v", 0.0, 1000.0),
            read_sensor(sensors, "current_a", 0.0, 1000.0),
            read_sensor(sensors, "cpu_percent", 0.0, 100.0),
            read_sensor(sensors, "memory_percent", 0.0, 100.0),
        },
    };
    if (root.contains("network")) {
        result.network = networking::parse_client_config(root.at("network"));
    }
    if (root.contains("faults")) {
        result.faults = parse_fault_config(root.at("faults"));
    }
    return result;
}

Config load_config(const std::filesystem::path& path) {
    std::ifstream input(path);
    if (!input) {
        throw std::runtime_error("cannot open config file " + path.string());
    }
    try {
        return parse_config(input);
    } catch (const std::runtime_error& error) {
        throw std::runtime_error(path.string() + ": " + error.what());
    }
}

}  // namespace device
