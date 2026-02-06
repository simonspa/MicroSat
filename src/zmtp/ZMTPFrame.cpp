/**
 * @file
 * @brief MicroSat ZMTP Frame Implementation
 *
 * @copyright Copyright (c) 2026 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#include "ZMTPFrame.h"
#include "ZMTPTypes.h"

#include <cstring>

#if defined(ESP8266)
#include <ESPAsyncTCP.h>
#elif defined(ESP32)
#include <AsyncTCP.h>
#else
#error "Detected neither ESP8266 nor ESP32"
#endif

ZMTPFrame::ZMTPFrame() : flags(0), size(0), data(nullptr), owns_data(false) {}

ZMTPFrame::ZMTPFrame(uint8_t flags, const char* data, size_t size)
    : flags(flags), size(size), data(nullptr), owns_data(true) {
    if(size > 0 && data) {
        this->data = static_cast<char*>(malloc(size));
        if(this->data) {
            std::memcpy(this->data, data, size);
        }
    }

    // Set LONG flag if needed
    if(size > 255) {
        this->flags |= ZMTP_FLAG_LONG;
    }
}

ZMTPFrame::ZMTPFrame(uint8_t flags, size_t size) : flags(flags), size(size), data(nullptr), owns_data(true) {
    allocate(size);

    // Set LONG flag if needed
    if(size > 255) {
        this->flags |= ZMTP_FLAG_LONG;
    }
}

ZMTPFrame::~ZMTPFrame() {
    cleanup();
}

ZMTPFrame::ZMTPFrame(ZMTPFrame&& other) noexcept
    : flags(other.flags), size(other.size), data(other.data), owns_data(other.owns_data) {
    other.data = nullptr;
    other.owns_data = false;
    other.size = 0;
}

ZMTPFrame& ZMTPFrame::operator=(ZMTPFrame&& other) noexcept {
    if(this != &other) {
        cleanup();

        flags = other.flags;
        size = other.size;
        data = other.data;
        owns_data = other.owns_data;

        other.data = nullptr;
        other.owns_data = false;
        other.size = 0;
    }
    return *this;
}

void ZMTPFrame::cleanup() {
    if(owns_data && data) {
        free(data);
        data = nullptr;
    }
}

void ZMTPFrame::setMore(bool more) {
    if(more) {
        flags |= ZMTP_FLAG_MORE;
    } else {
        flags &= ~ZMTP_FLAG_MORE;
    }
}

void ZMTPFrame::setCommand(bool cmd) {
    if(cmd) {
        flags |= ZMTP_FLAG_COMMAND;
    } else {
        flags &= ~ZMTP_FLAG_COMMAND;
    }
}

void ZMTPFrame::allocate(size_t new_size) {
    cleanup();
    if(new_size > 0) {
        data = static_cast<char*>(malloc(new_size));
        owns_data = true;
        size = new_size;
    }
}

char* ZMTPFrame::release() {
    char* ptr = data;
    data = nullptr;
    owns_data = false;
    return ptr;
}

bool ZMTPFrame::send(AsyncClient* client) {
    if(!client || !client->connected()) {
        return false;
    }

    // Check if we can add data to the buffer
    size_t frame_overhead = 1 + (isLong() ? 8 : 1); // flags + size field
    size_t total_size = frame_overhead + size;

    if(client->space() < total_size) {
        // Not enough space in send buffer
        return false;
    }

    // Write flags
    client->add(reinterpret_cast<const char*>(&flags), 1);

    // Write size
    if(flags & ZMTP_FLAG_LONG) {
        uint64_t net_size = htonll(static_cast<uint64_t>(size));
        client->add(reinterpret_cast<const char*>(&net_size), 8);
    } else {
        uint8_t short_size = static_cast<uint8_t>(size);
        client->add(reinterpret_cast<const char*>(&short_size), 1);
    }

    // Write data
    if(size > 0 && data) {
        client->add(data, size);
    }

    // Send if no more frames
    if(!(flags & ZMTP_FLAG_MORE)) {
        client->send();
    }

    return true;
}
