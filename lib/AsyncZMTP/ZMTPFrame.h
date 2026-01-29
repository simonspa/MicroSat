/**
 * @file
 * @brief MicroSat ZMTP Frame
 *
 * @copyright Copyright (c) 2026 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#pragma once

#include <cstdint>
#include <cstdlib>
#include "ZMTPTypes.h"

class AsyncClient;

class ZMTPFrame {
public:
    uint8_t flags;
    size_t size;
    char* data;
    bool owns_data;

    // Constructors
    ZMTPFrame();
    ZMTPFrame(uint8_t flags, const char* data, size_t size);
    ZMTPFrame(uint8_t flags, size_t size); // Allocates buffer

    // Destructor
    ~ZMTPFrame();

    // Move semantics
    ZMTPFrame(ZMTPFrame&& other) noexcept;
    ZMTPFrame& operator=(ZMTPFrame&& other) noexcept;

    // Disable copy to prevent double-free
    ZMTPFrame(const ZMTPFrame&) = delete;
    ZMTPFrame& operator=(const ZMTPFrame&) = delete;

    // Flag accessors
    bool hasMore() const { return flags & ZMTP_FLAG_MORE; }
    bool isLong() const { return flags & ZMTP_FLAG_LONG; }
    bool isCommand() const { return flags & ZMTP_FLAG_COMMAND; }

    // Set flags
    void setMore(bool more);
    void setCommand(bool cmd);

    // Send this frame to a client
    bool send(AsyncClient* client);

    // Allocate data buffer
    void allocate(size_t new_size);

    // Release ownership of data
    char* release();

private:
    void cleanup();
};
