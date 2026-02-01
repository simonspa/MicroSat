/**
 * @file
 * @brief MicroSat Asynchronous ZMTP Client Implementation
 *
 * @copyright Copyright (c) 2026 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#pragma once

#include "AsyncZMTPClient.h"
#include "log.h"

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
AsyncZMTPClient<SocketOut, SocketIn>::AsyncZMTPClient(AsyncClient* tcp_client, AsyncZMTPServer<SocketOut, SocketIn>* server)
    : ZMTPBaseClient<SocketOut, SocketIn>(0x01), tcp_client_(tcp_client), server_(server) {}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
void AsyncZMTPClient<SocketOut, SocketIn>::onHandshakeComplete() {
    server_->onClientConnected(this);
}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
void AsyncZMTPClient<SocketOut, SocketIn>::onConnectedData(const uint8_t* data, size_t len) {

    LOGS(TRACE, "LINK", "Processing incoming data with length " + std::to_string(len));
    if(this->getState() != ZMTPBaseClient<SocketOut, SocketIn>::CONNECTED) {
        return;
    }

    // Parser may return multiple frames from a single buffer
    // Keep parsing until no more complete frames are available
    size_t offset = 0;
    while(offset < len) {
        ZMTPFrame* frame = nullptr;
        size_t consumed = 0;

        // Parser will consume data incrementally
        if(this->frame_parser_.parse(data + offset, len - offset, &frame, consumed)) {
            if(frame) {
                LOGS(TRACE,
                     "LINK",
                     "Frame parsed: flags=" + std::to_string(frame->flags) + " size=" + std::to_string(frame->size));
                // Pass frame to server (server takes ownership)
                server_->handleFrameReceived(this, frame);
            }

            offset += consumed;
            LOGS(TRACE,
                 "LINK",
                 "Consumed " + std::to_string(consumed) + " bytes, offset " + std::to_string(offset) + ", len " +
                     std::to_string(len));
        } else {
            // No complete frame available yet, parser is waiting for more data

            LOGS(TRACE,
                 "LINK",
                 "Parser needs more data, consumed=" + std::to_string(consumed) +
                     " remaining=" + std::to_string(len - offset));
            break;
        }
    }
}
