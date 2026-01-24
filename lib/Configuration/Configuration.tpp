/**
 * @file
 * @brief MicroSat Configuration template methods
 *
 * @copyright Copyright (c) 2024 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#pragma once

#include <stdexcept>

#include "Configuration.h"

template <typename T> bool fromValue(const Value& val, T& retval) {

    // Value is directly held by variant:
    if constexpr(is_one_of<T, Value>()) {
        // If it's one of the supported vector types but we have a std::monostate, return an empty vector since this is
        // what we build from an empty msgpack array:
        if(is_vector_v<T> && std::holds_alternative<std::monostate>(val)) {
            retval = {};
        }

        retval = std::get<T>(val);
    } else if constexpr(std::is_arithmetic_v<T>) {
        if(std::holds_alternative<std::int64_t>(val)) {
            retval = static_cast<T>(std::get<std::int64_t>(val));
        } else {
            retval = static_cast<T>(std::get<double>(val));
        }
    } else if constexpr(is_vector_v<T>) {
        using U = typename T::value_type;

        if(std::holds_alternative<std::monostate>(val)) {
            // When asking for a vector but we get NIL, let's return an empty vector of the right type because we also
            // set std::monostate when encountering an empty msgpack array
            retval = {};
        } else if constexpr(std::is_arithmetic_v<U>) {
            if(std::holds_alternative<std::vector<std::int64_t>>(val)) {
                const auto vec = std::get<std::vector<std::int64_t>>(val);
                retval = T(vec.begin(), vec.end());
            } else {
                const auto vec = std::get<std::vector<double>>(val);
                retval = T(vec.begin(), vec.end());
            }
        } else {
            return false;
        }
    } else {
        return false;
    }
    return true;
}

template <typename T> bool toValue(const T& val, Value& retval) {
    if constexpr(std::is_same_v<T, Value>) {
        retval = val;
    } else if constexpr(is_one_of<T, Value>()) {
        retval = {val};
    } else if constexpr(is_bounded_type_array_v<char, T> || std::is_same_v<std::string_view, T>) {
        // special case for char-array constructed strings and string_view
        retval = {std::string(val)};
    } else if constexpr(std::is_integral_v<T>) {
        retval = {static_cast<std::int64_t>(val)};
    } else if constexpr(std::is_floating_point_v<T>) {
        retval = {static_cast<double>(val)};
    } else if constexpr(is_vector_v<T>) {
        using U = typename T::value_type;

        if constexpr(std::is_integral_v<U>) {
            std::vector<std::int64_t> nval {};
            nval.reserve(val.size());
            for(auto val_elem : val) {
                nval.emplace_back(static_cast<std::int64_t>(val_elem));
            }

            retval = {nval};
        } else if constexpr(std::is_floating_point_v<U>) {
            const std::vector<double> nval {val.begin(), val.end()};
            retval = {nval};
        } else {
            return false;
        }
    } else {
        return false;
    }
    return true;
}

template <typename T> T Configuration::get(const std::string& key, const T& def) {
    if(has(key)) {
        const auto& dictval = config_.at(key);
        T val;
        if(fromValue(dictval, val)) {
            return val;
        }
    }
    // Set the default
    set(key, def);
    return def;
}

template <typename T> std::vector<T> Configuration::getArray(const std::string& key, const std::vector<T>& def) {
    if(has(key)) {
        const auto& dictval = config_.at(key);
        std::vector<T> val;
        if(fromValue(dictval, val)) {
            return val;
        }
    }
    // Set the default
    set(key, def);
    return def;
}

template <typename T> void Configuration::set(const std::string& key, const T& val) {
    Value cfg_val;
    if(toValue(val, cfg_val)) {
        config_[key] = cfg_val;
    }
}
