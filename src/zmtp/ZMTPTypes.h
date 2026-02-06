/**
 * @file
 * @brief MicroSat ZMTP Stack types
 *
 * @copyright Copyright (c) 2026 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#pragma once

#include <cstdint>
#include <cstring>
#include <machine/endian.h>

#if _BYTE_ORDER == _LITTLE_ENDIAN
#define htonll(_x) __bswap64(_x)
#define ntohll(_x) __bswap64(_x)
#else
#define htonll(_x) ((__uint64_t)(_x))
#define ntohll(_x) ((__uint64_t)(_x))
#endif

// ZMTP Socket Types
enum class ZMTPSocketType : uint8_t {
    PUB,
    SUB,
    REQ,
    REP,
    PULL,
    PUSH,
    XPUB,
    XSUB,
    PAIR,
    DEALER,
    ROUTER
};

// ZMTP v3 Greeting structure (64 bytes total)
struct zmtp_greeting_t {
    uint8_t signature[10]; // 0xFF + padding + 0x7F
    uint8_t version[2];    // Major, Minor versions
    uint8_t mechanism[20]; // "NULL" + padding
    uint8_t as_server[1];  // 0x00 for client, 0x01 for server
    uint8_t filler[31];    // Reserved (padding)
} __attribute__((packed));

// ZMTP Frame flags
constexpr uint8_t ZMTP_FLAG_MORE = 0x01;    // More frames follow
constexpr uint8_t ZMTP_FLAG_LONG = 0x02;    // 8-byte size field
constexpr uint8_t ZMTP_FLAG_COMMAND = 0x04; // Command frame

// Default configuration
constexpr size_t ZMTP_DEFAULT_MAX_FRAME_SIZE = 65536; // 64KB
constexpr size_t ZMTP_RX_BUFFER_SIZE = 2048;          // 2KB per client
constexpr size_t ZMTP_GREETING_SIZE = 64;

// Helper functions for socket type conversion
inline const char* socketTypeToString(ZMTPSocketType type) {
    switch(type) {
    case ZMTPSocketType::PUB: return "PUB";
    case ZMTPSocketType::SUB: return "SUB";
    case ZMTPSocketType::REQ: return "REQ";
    case ZMTPSocketType::REP: return "REP";
    case ZMTPSocketType::PULL: return "PULL";
    case ZMTPSocketType::PUSH: return "PUSH";
    case ZMTPSocketType::XPUB: return "XPUB";
    case ZMTPSocketType::XSUB: return "XSUB";
    case ZMTPSocketType::PAIR: return "PAIR";
    case ZMTPSocketType::DEALER: return "DEALER";
    case ZMTPSocketType::ROUTER: return "ROUTER";
    default: return "UNKNOWN";
    }
}

inline size_t socketTypeStringLength(ZMTPSocketType type) {
    switch(type) {
    case ZMTPSocketType::PUB:
    case ZMTPSocketType::SUB:
    case ZMTPSocketType::REQ:
    case ZMTPSocketType::REP: return 3;
    case ZMTPSocketType::PULL:
    case ZMTPSocketType::PUSH:
    case ZMTPSocketType::XPUB:
    case ZMTPSocketType::XSUB:
    case ZMTPSocketType::PAIR: return 4;
    case ZMTPSocketType::DEALER:
    case ZMTPSocketType::ROUTER: return 6;
    default: return 0;
    }
}

inline bool verifySocketType(const char* data, size_t length, ZMTPSocketType expected) {
    const char* expected_str = socketTypeToString(expected);
    size_t expected_len = socketTypeStringLength(expected);
    // If length matches, compare directly (usual situation)
    bool direct_match = (length == expected_len) && (std::memcmp(data, expected_str, expected_len) == 0);
    // If length is larger, compare with one offset, this matches PUB with XPUB and SUB with XSUB
    bool sub_match = (length > expected_len) && (std::memcmp(data + 1, expected_str, expected_len) == 0);
    return direct_match || sub_match;
}
