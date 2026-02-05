/**
 * @file
 * @brief MicroSat Configuration implementation
 *
 * @copyright Copyright (c) 2024 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#include "Configuration.h"
#include "log.h"

#include <MsgPack.h>

#include <chrono>
#include <cstdint>
#include <ios>
#include <sstream>
#include <string>
#include <type_traits>
#include <typeinfo>
#include <utility>
#include <variant>
#include <vector>

std::string strValue(const Value& val) {
    std::ostringstream out {};

    std::visit(
        [&](auto&& arg) {
            using T = std::decay_t<decltype(arg)>;
            if constexpr(std::is_same_v<T, std::monostate>) {
                out << "NIL";
            } else if constexpr(std::is_same_v<T, bool>) {
                out << std::boolalpha << arg;
            } else if constexpr(std::is_same_v<T, std::vector<bool>>) {
                out << "[" << std::boolalpha;
                for(const auto& val : arg) {
                    out << val << ",";
                }
                out << "]";
            } else if constexpr(std::is_same_v<T, std::vector<char>>) {
                out << "[" << std::hex;
                for(const auto& val : arg) {
                    out << "0x" << static_cast<int>(val) << ",";
                }
                out << "]";
            } else if constexpr(is_vector_v<T>) {
                out << "[";
                for(const auto& val : arg) {
                    out << val << ",";
                }
                out << "]";
            } else {
                out << arg;
            }
        },
        val);

    return out.str();
}

void pack_value_msgpack(MsgPack::Packer& packer, const Value& value) {

    std::visit(
        [&](auto&& arg) {
            using T = std::decay_t<decltype(arg)>;
            if constexpr(std::is_same_v<T, std::monostate>) {
                // std::monostate => nil
                packer.packNil();
            } else if constexpr(std::is_same_v<T, std::string>) {
                packer.pack(arg.c_str());
            } else if constexpr(std::is_same_v<T, std::vector<std::string>>) {
                packer.packArraySize(arg.size());
                for(const auto& a : arg) {
                    packer.pack(a.c_str());
                }
            } else {
                packer.pack(arg);
            }
        },
        value);
}

void unpack_value_msgpack(MsgPack::Unpacker& unpacker, Value& value) {

    if(unpacker.isNil()) {
        value = std::monostate();
    } else if(unpacker.isBool()) {
        value = unpacker.unpackBool();
    } else if(unpacker.isInt() || unpacker.isUInt()) {
        std::int64_t val;
        unpacker.unpack(val);
        value = val;
    } else if(unpacker.isFloat32() || unpacker.isFloat64()) {
        double val;
        unpacker.unpack(val);
        value = val;
    } else if(unpacker.isBin()) {
        std::vector<char> bin;
        unpacker.unpack(bin);
        value = bin;
    } else if(unpacker.isStr()) {
        String str;
        unpacker.unpack(str);
        value = std::string(str.c_str());
    } else if(unpacker.isArray()) {
        const size_t size = unpacker.unpackArraySize();

        if(unpacker.isNil()) {
            value = std::monostate();
        } else if(unpacker.isBool()) {
            std::vector<bool> arr;
            for(size_t a = 0; a < size; ++a) {
                bool val;
                unpacker.unpack(val);
                arr.emplace_back(val);
            }
            value = arr;
        } else if(unpacker.isInt() || unpacker.isUInt()) {
            std::vector<std::int64_t> arr;
            for(size_t a = 0; a < size; ++a) {
                std::int64_t val;
                unpacker.unpack(val);
                arr.emplace_back(val);
            }
            value = arr;
        } else if(unpacker.isFloat32() || unpacker.isFloat64()) {
            std::vector<double> arr;
            for(size_t a = 0; a < size; ++a) {
                double val;
                unpacker.unpack(val);
                arr.emplace_back(val);
            }
            value = arr;
        } else if(unpacker.isStr()) {
            std::vector<std::string> arr;
            for(size_t a = 0; a < size; ++a) {
                String str;
                unpacker.unpack(str);
                arr.emplace_back(str.c_str());
            }
            value = arr;
        }
    } else {
        LOG(CRITICAL, "Cannot unpack MsgPack structure, item is unsupported");
    }
}

void List::to_msgpack(MsgPack::Packer& packer) const {
    packer.packArraySize(this->size());

    for(auto const& val : *this) {
        pack_value_msgpack(packer, val);
    }
}

void List::from_msgpack(MsgPack::Unpacker& unpacker) {
    // Unpack map
    if(!unpacker.isArray()) {
        LOG(CRITICAL, "MsgPack structure is not an array, aborting unpacking");
        return;
    }

    const size_t size = unpacker.unpackArraySize();
    this->clear();

    for(size_t a = 0; a < size; ++a) {
        auto value = Value();
        unpack_value_msgpack(unpacker, value);
        this->emplace_back(std::move(value));
    }
}

void Dictionary::to_msgpack(MsgPack::Packer& packer) const {
    packer.packMapSize(this->size());

    for(auto const& [key, val] : *this) {
        packer.pack(key.c_str());
        pack_value_msgpack(packer, val);
    }
}

void Dictionary::from_msgpack(MsgPack::Unpacker& unpacker) {
    // Unpack map
    if(!unpacker.isMap()) {
        LOG(CRITICAL, "MsgPack structure is not a map, aborting unpacking");
        return;
    }

    // Unpack map
    const size_t size = unpacker.unpackMapSize();
    this->clear();

    for(size_t a = 0; a < size; ++a) {
        // Unpack key
        String key;
        if(!unpacker.isStr()) {
            LOG(CRITICAL, "MsgPack map key is not a string, aborting unpacking");
            return;
        }
        unpacker.unpack(key);

        // Unpack value
        auto value = Value();
        unpack_value_msgpack(unpacker, value);

        // Insert / overwrite in the map
        this->insert_or_assign(key.c_str(), std::move(value));
    }
}

std::size_t Configuration::count(std::initializer_list<std::string> keys) const {
    if(keys.size() == 0) {
        return 0;
    }

    std::size_t found = 0;
    for(const auto& key : keys) {
        if(has(key)) {
            found++;
        }
    }
    return found;
}

std::string Configuration::getText(const std::string& key) const {
    return strValue(config_.at(key));
}

std::string Configuration::getText(const std::string& key, const std::string& def) {
    if(!has(key)) {
        return def;
    }
    return getText(key);
}

/**
 * All keys that are already defined earlier in this configuration will be overridden.
 */
void Configuration::merge(const Configuration& other) {
    for(const auto& [key, value] : other.config_) {
        set(key, value);
    }
}
