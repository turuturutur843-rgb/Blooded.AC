#pragma once

#include <json.hpp>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace BloodedVR::Json {
    using nlohmann::json;

    inline std::string Text(const json& from, const char* key) {
        return from.is_object() && from.contains(key) && from[key].is_string() ? from[key].get<std::string>() : "";
    }

    inline std::int64_t Number(const json& from, const char* key) {
        return from.is_object() && from.contains(key) && from[key].is_number_integer() ? from[key].get<std::int64_t>() : 0;
    }

    inline float Real(const json& from, const char* key) { return from.is_object() && from.contains(key) && from[key].is_number() ? from[key].get<float>() : 0.0f; }

    inline bool Yes(const json& from, const char* key, bool other) { return from.is_object() && from.contains(key) && from[key].is_boolean() ? from[key].get<bool>() : other; }

    inline json Part(const json& from, const char* key) { return from.is_object() && from.contains(key) ? from[key] : json(); }

    template <typename T>
    std::vector<T> Numbers(const json& from, const char* key, std::size_t most) {
        std::vector<T> numbers;
        const json list = Part(from, key);
        if (!list.is_array() || list.size() > most) return numbers;
        for (const json& number : list) numbers.push_back(number.is_number_integer() ? static_cast<T>(number.get<std::int64_t>()) : T{});
        return numbers;
    }
}
