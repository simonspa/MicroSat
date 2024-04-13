#pragma once

#include <stdexcept>

#include "Configuration.h"

    template <typename T> T fromValue(const Value& val) {

        // Value is directly held by variant:
        if constexpr(is_one_of<T, Value>()) {
            // If it's one of the supported vector types but we have a std::monostate, return an empty vector since this is
            // what we build from an empty msgpack array:
            if (is_vector_v<T> && std::holds_alternative<std::monostate>(val)) {
                return {};
            }

            return std::get<T>(val);
        } else if constexpr(std::is_arithmetic_v<T>) {
            if(std::holds_alternative<std::int64_t>(val)) {
                return static_cast<T>(std::get<std::int64_t>(val));
            } else {
                return static_cast<T>(std::get<double>(val));
            }
        } else if constexpr(is_vector_v<T>) {
            using U = typename T::value_type;

            if(std::holds_alternative<std::monostate>(val)) {
                // When asking for a vector but we get NIL, let's return an empty vector of the right type because we also
                // set std::monostate when encountering an empty msgpack array
                return {};
            } else if constexpr(std::is_arithmetic_v<U>) {
                if(std::holds_alternative<std::vector<std::int64_t>>(val)) {
                    const auto vec = std::get<std::vector<std::int64_t>>(val);
                    return T(vec.begin(), vec.end());
                } else {
                    const auto vec = std::get<std::vector<double>>(val);
                    return T(vec.begin(), vec.end());
                }
            } else {
                throw std::bad_variant_access();
            }
        } else {
            throw std::bad_variant_access();
        }
    }

    template <typename T> Value toValue(const T& val) {
        if constexpr(std::is_same_v<T, Value>) {
            return val;
        } else if constexpr(is_one_of<T, Value>()) {
            return {val};
        } else if constexpr(is_bounded_type_array_v<char, T> || std::is_same_v<std::string_view, T>) {
            // special case for char-array constructed strings and string_view
            return {std::string(val)};
        } else if constexpr(std::is_integral_v<T>) {
            if (val > std::numeric_limits<std::int64_t>::max()) {
                throw std::overflow_error("type overflow");
            }
            return {static_cast<std::int64_t>(val)};
        } else if constexpr(std::is_floating_point_v<T>) {
            return {static_cast<double>(val)};
        } else if constexpr(is_vector_v<T>) {
            using U = typename T::value_type;

            if constexpr(std::is_integral_v<U>) {
                std::vector<std::int64_t> nval {};
                nval.reserve(val.size());
                for (auto val_elem : val) {
                    if (val_elem > std::numeric_limits<std::int64_t>::max()) {
                        throw std::overflow_error("type overflow");
                    }
                    nval.emplace_back(static_cast<std::int64_t>(val_elem));
                }

                return {nval};
            } else if constexpr(std::is_floating_point_v<U>) {
                const std::vector<double> nval {val.begin(), val.end()};
                return {nval};
            } else {
                throw std::bad_cast();
            }
        } else {
            throw std::bad_cast();
        }
    }
