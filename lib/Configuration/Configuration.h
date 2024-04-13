
#pragma once

#include <chrono>
#include <cstdint>
#include <map>
#include <string>
#include <type_traits>
#include <variant>
#include <vector>

#define DEBUGLOG_DEFAULT_LOG_LEVEL_TRACE
#include <DebugLog.h>
#include <MsgPack.h>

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
 * @return Value in the type of the requested template parameter
 *
 * @throws invalid_argument If the conversion to the requested type did not succeed
 * @throws bad_variant_access If no suitable conversion was found and direct access did not succeed
 */
template <typename T> T fromValue(const Value& val);

/**
 * @brief Set value from provided type
 * @return Value
 *
 * @throws invalid_argument If the conversion from the provided type did not succeed
 * @throws bad_variant_access If no suitable conversion was found and direct assignment did not succeed
 */
template <typename T> Value toValue(const T& value);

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

// Include template members
#include "Configuration.tpp"
