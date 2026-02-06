/**
 * @file
 * @brief MicroSat Configuration
 *
 * @copyright Copyright (c) 2024 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#pragma once

#include <chrono>
#include <cstdint>
#include <map>
#include <string>
#include <type_traits>
#include <variant>
#include <vector>

/* Forward-declare MsgPack to avoid inclusion */
namespace arduino::msgpack {
    class Packer;
    class Unpacker;
} // namespace arduino::msgpack
namespace MsgPack = arduino::msgpack;

/** Check if a type can be held by a variant */
template <class T, class U> struct is_one_of;
template <class T, class... Ts>
struct is_one_of<T, std::variant<Ts...>> : std::bool_constant<(std::is_same_v<T, Ts> || ...)> {};

// Type trait for std::vector
template <class T> struct is_vector : std::false_type {};
template <typename T> struct is_vector<std::vector<T>> : std::true_type {};
template <class T> inline constexpr bool is_vector_v = is_vector<T>::value;

// Type trait for bounded C arrays of given type
template <typename U, typename T> struct is_bounded_type_array : std::false_type {};
template <typename U, typename T, std::size_t N>
// NOLINTNEXTLINE(*-avoid-c-arrays)
struct is_bounded_type_array<U, T[N]> : std::conditional_t<std::is_same_v<T, U>, std::true_type, std::false_type> {};
template <typename U, typename T> inline constexpr bool is_bounded_type_array_v = is_bounded_type_array<U, T>::value;

/**
 * Value type for Dictionary using std::variant
 *
 * Allowed types: nil, bool, long int, double, string, time point and vectors thereof
 */
using Value = std::variant<std::monostate,
                           bool,
                           std::int64_t,
                           double,
                           std::string,
                           std::vector<bool>,
                           std::vector<char>,
                           std::vector<std::int64_t>,
                           std::vector<double>,
                           std::vector<std::string>>;

void pack_value_msgpack(MsgPack::Packer& packer, const Value& value);

/**
 * @brief Convert value to string representation
 * @return String representation of the value
 */
std::string strValue(const Value& val);

/**
 * @brief Get value in requested type
 * @param val Input value
 * @param retval Output value in target type
 * @return True if value could be converted and false otherwise
 */
template <typename T> bool fromValue(const Value& val, T& retval);

/**
 * @brief Set value from provided type
 * @param val Input value in source type
 * @param retval Output value
 * @return True if value could be converted and false otherwise
 */
template <typename T> bool toValue(const T& val, Value& retval);

/**
 * List type with serialization functions for MessagePack
 */
class List final : public std::vector<Value> {
public:
    /** Pack list with msgpack */
    void to_msgpack(MsgPack::Packer& packer) const;

    /** Unpack list with msgpack */
    void from_msgpack(MsgPack::Unpacker& unpacker);
};

/**
 * Dictionary type with serialization functions for MessagePack
 */
class Dictionary final : public std::map<std::string, Value> {
public:
    /** Pack list with msgpack */
    void to_msgpack(MsgPack::Packer& packer) const;

    /** Unpack list with msgpack */
    void from_msgpack(MsgPack::Unpacker& unpacker);
};

/**
 * @brief Generic configuration object storing keys
 *
 * The configuration holds a set of keys with arbitrary values that are internally stored as std::variant.
 */
class Configuration {

public:
    /**
     * @brief Construct an empty configuration object
     */
    Configuration() = default;
    ~Configuration() = default;

    /**
     * @brief Construct a configuration object from a dictionary
     *
     * @param dict Dictionary to construct config object from
     */
    Configuration(const Dictionary& dict) : config_(dict) {}

    // Default copy/move constructor/assignment
    Configuration(const Configuration&) = default;
    Configuration& operator=(const Configuration&) = default;
    Configuration(Configuration&&) noexcept = default;
    Configuration& operator=(Configuration&&) = default;

    /**
     * @brief Check if key is defined
     * @param key Key to check for existence
     * @return True if key exists, false otherwise
     */
    bool has(const std::string& key) const { return config_.count(key); }

    /**
     * @brief Check how many of the given keys are defined
     *
     * This is useful to check if two or more conflicting config keys that are defined.
     *
     * @param keys Keys to check for existence
     * @return number of existing keys from the given list
     */
    std::size_t count(std::initializer_list<std::string> keys) const;

    /**
     * @brief Get value of a key in requested type or default value if it does not exists
     * @param key Key to get value of
     * @param def Default value to use if key is not defined
     * @return Value of the key in the type of the requested template parameter
     *         or the default value if the key does not exists
     */
    template <typename T> T get(const std::string& key, const T& def);

    /**
     * @brief Get values for a key containing an array or default array if it does not exists
     * @param key Key to get values of
     * @param def Default value array to use if key is not defined
     * @return List of values in the array in the requested template parameter
     *         or the default array if the key does not exist
     */
    template <typename T> std::vector<T> getArray(const std::string& key, const std::vector<T>& def);

    /**
     * @brief Get literal value of a key as string
     * @param key Key to get values of
     * @return Literal value of the key
     * @note This function does also not remove quotation marks in strings
     */
    std::string getText(const std::string& key) const;

    /**
     * @brief Get literal value of a key as string or a default if it does not exists
     * @param key Key to get values of
     * @param def Default value to use if key is not defined
     * @return Literal value of the key or the default value if the key does not exists
     * @note This function does also not remove quotation marks in strings
     */
    std::string getText(const std::string& key, const std::string& def);

    /**
     * @brief Set value for a key in a given type
     * @param key Key to set value of
     * @param val Value to assign to the key
     */
    template <typename T> void set(const std::string& key, const T& val);

    /**
     * @brief Set list of values for a key in a given type
     * @param key Key to set values of
     * @param val List of values to assign to the key
     */
    template <typename T> void setArray(const std::string& key, const std::vector<T>& val) { set<std::vector<T>>(key, val); }

    /**
     * @brief Return total number of key / value pairs
     *
     * This also counts internal keys.
     *
     * @return Number of settings
     */
    std::size_t size() const { return config_.size(); }

    /**
     * @brief Update with keys from another configuration, potentially overriding keys in this configuration
     * @param other Configuration to merge this one with
     */
    void merge(const Configuration& other);

    Dictionary getDictionary() const { return config_; }

private:
    Dictionary config_;
};

// Include template members
#include "Configuration.tpp"
