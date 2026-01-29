/**
 * @file
 * @brief MicroSat ZMTP Parser
 *
 * @copyright Copyright (c) 2026 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#pragma once

#include <cstdint>
#include "ZMTPFrame.h"
#include "ZMTPTypes.h"

/**
 * @class ZMTPFrameParser
 * @brief A parser class which allows to incrementally parse incoming data to build full ZMTP frames from
 * @details This parser has an internal state to keep track of required data to build a full frame. Data can be fed
 *          incrementally and the previous parsing state persists between calls.
 */
class ZMTPFrameParser {
public:
    /* State of the parser */
    enum State {
        PARSE_FLAGS,
        PARSE_SIZE_SHORT,
        PARSE_SIZE_LONG,
        PARSE_DATA
    };

    ZMTPFrameParser();
    ~ZMTPFrameParser();

    /**
     * @brief Feed data to parser
     * @details Returns true if a complete frame was parsed, out_frame will point to the completed frame and caller takes
     *          ownership of the frame. Returns false if no full frame could be built. The bytes_consumed parameter holds
     *          the number of bytes the parser has consumed from the input buffer, if this is smaller than len, the parser
     *          can be called again to continue processing data
     *
     * @param data Data to be added to the buffer
     * @param len Length of data to be added
     * @param out_frame Fully parsed frame
     * @param bytes_consumed Number of bytes consumed from the input data
     * @return True of the full frame is ready, false otherwise
     */
    bool parse(const uint8_t* data, size_t len, ZMTPFrame** out_frame, size_t& bytes_consumed);

    /**
     * @brief Get current state of the parser
     * @return Parser state
     */
    State getState() const { return state_; }

private:
    /* @brief Reset parser after a full frame has been built */
    void reset();

    /* Parse the first byte of the frame containing the flags */
    bool parse_flags(const uint8_t* data, size_t len, size_t& consumed);

    /* Parse the size field of the frame, either 1 or 8 bytes, depending on the flags */
    bool parse_size(const uint8_t* data, size_t len, size_t& consumed);

    /* Parse the data, with the length read from the size field */
    bool parse_data(const uint8_t* data, size_t len, size_t& consumed);

private:
    State state_;
    ZMTPFrame current_frame_;
    size_t bytes_needed_;
    size_t bytes_parsed_;
    uint8_t size_buffer_[8];
    size_t max_frame_size_;
};
