/**
 * @file
 * @brief MicroSat ZMTP Frame Parser Implementation
 *
 * @copyright Copyright (c) 2026 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#include "ZMTPFrameParser.h"
#include "log.h"
#include "ZMTPTypes.h"

#include <algorithm>
#include <cstring>
#include <string>
#include <utility>

ZMTPFrameParser::ZMTPFrameParser()
    : state_(PARSE_FLAGS), bytes_needed_(1), bytes_parsed_(0), max_frame_size_(ZMTP_DEFAULT_MAX_FRAME_SIZE) {
    std::memset(size_buffer_, 0, sizeof(size_buffer_));
}

ZMTPFrameParser::~ZMTPFrameParser() {}

void ZMTPFrameParser::reset() {
    state_ = PARSE_FLAGS;
    bytes_needed_ = 1;
    bytes_parsed_ = 0;
    current_frame_ = ZMTPFrame();
    std::memset(size_buffer_, 0, sizeof(size_buffer_));
}

bool ZMTPFrameParser::parse(const uint8_t* data, size_t len, ZMTPFrame** out_frame, size_t& bytes_consumed) {

    // Number of bytes consumed in this parse run
    bytes_consumed = 0;

    while(bytes_consumed < len) {
        size_t consumed = 0;
        bool frame_complete = false;

        switch(state_) {
        case PARSE_FLAGS: frame_complete = parse_flags(data + bytes_consumed, len - bytes_consumed, consumed); break;
        case PARSE_SIZE_SHORT:
        case PARSE_SIZE_LONG: frame_complete = parse_size(data + bytes_consumed, len - bytes_consumed, consumed); break;
        case PARSE_DATA: frame_complete = parse_data(data + bytes_consumed, len - bytes_consumed, consumed); break;
        }

        // Report how many bytes we consumed
        bytes_consumed += consumed;

        if(frame_complete) {
            LOGS(TRACE,
                 "LINK",
                 "Completed frame with flags " + std::to_string(current_frame_.flags) + ", size " +
                     std::to_string(current_frame_.size));
            // Transfer ownership to caller
            *out_frame = new ZMTPFrame(std::move(current_frame_));

            // Reset parser for next frame
            reset();
            return true;
        }

        // If no bytes were consumed, we need more data
        if(consumed == 0) {
            break;
        }
    }

    LOGS(TRACE, "LINK", "No complete frame built, consumed " + std::to_string(bytes_consumed) + " bytes, waiting for more");
    return false;
}

bool ZMTPFrameParser::parse_flags(const uint8_t* data, size_t len, size_t& consumed) {
    if(len < 1) {
        consumed = 0;
        return false;
    }

    current_frame_.flags = data[0];
    consumed = 1;

    // Determine next state based on LONG flag
    if(current_frame_.flags & ZMTP_FLAG_LONG) {
        state_ = PARSE_SIZE_LONG;
        bytes_needed_ = 8;
    } else {
        state_ = PARSE_SIZE_SHORT;
        bytes_needed_ = 1;
    }

    bytes_parsed_ = 0;
    return false;
}

bool ZMTPFrameParser::parse_size(const uint8_t* data, size_t len, size_t& consumed) {
    size_t to_copy = std::min(len, bytes_needed_ - bytes_parsed_);
    std::memcpy(size_buffer_ + bytes_parsed_, data, to_copy);
    bytes_parsed_ += to_copy;
    consumed = to_copy;

    if(bytes_parsed_ == bytes_needed_) {
        // Size is complete
        if(state_ == PARSE_SIZE_LONG) {
            uint64_t net_size;
            std::memcpy(&net_size, size_buffer_, 8);
            current_frame_.size = static_cast<size_t>(ntohll(net_size));
        } else {
            current_frame_.size = size_buffer_[0];
        }

        // Check frame size limit
        if(current_frame_.size > max_frame_size_) {
            LOG(CRITICAL, "LINK", "Frame too large: " + std::to_string(current_frame_.size) + "b");
            reset();
            return false;
        }

        // Allocate data buffer
        if(current_frame_.size > 0) {
            current_frame_.allocate(current_frame_.size);
            if(!current_frame_.data) {
                LOG(CRITICAL, "LINK", "Frame allocation failed");
                reset();
                return false;
            }
            state_ = PARSE_DATA;
            bytes_parsed_ = 0;
            bytes_needed_ = current_frame_.size;
        } else {
            // Zero-length frame is complete
            return true;
        }
    }

    return false;
}

bool ZMTPFrameParser::parse_data(const uint8_t* data, size_t len, size_t& consumed) {
    size_t to_copy = std::min(len, bytes_needed_ - bytes_parsed_);
    std::memcpy(current_frame_.data + bytes_parsed_, data, to_copy);
    bytes_parsed_ += to_copy;
    consumed = to_copy;

    // Return true of frame is complete
    return bytes_parsed_ == bytes_needed_;
}
