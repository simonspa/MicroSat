#pragma once

#include <cstdint>
#include "ZMTPFrame.h"
#include "ZMTPTypes.h"

class ZMTPFrameParser {
public:
    enum ParseState {
        PARSE_FLAGS,
        PARSE_SIZE_SHORT,
        PARSE_SIZE_LONG,
        PARSE_DATA
    };

    ZMTPFrameParser();
    ~ZMTPFrameParser();

    //
    //

    /**
     * \brief Feed data to parser
     * \details Returns true if a complete frame was parsed, out_frame will point to the completed frame and caller takes
     *          ownership of the frame
     *
     * \param data Data to be added to the buffer
     * \param len Length of data to be added
     * \param out_frame Fully parsed frame
     * \return True of the full frame is ready, false otherwise
     */
    bool parse(const uint8_t* data, size_t len, ZMTPFrame** out_frame);

    /**
     * \brief Reset parser
     */
    void reset();

    /**
     * \brief Get current state of the parser
     * \return Parser state
     */
    ParseState getState() const { return state_; }

private:
    ParseState state_;
    ZMTPFrame current_frame_;
    size_t bytes_needed_;
    size_t bytes_parsed_;
    uint8_t size_buffer_[8];
    size_t max_frame_size_;

    bool parseFlags(const uint8_t* data, size_t len, size_t& consumed);
    bool parseSize(const uint8_t* data, size_t len, size_t& consumed);
    bool parseData(const uint8_t* data, size_t len, size_t& consumed);
};
