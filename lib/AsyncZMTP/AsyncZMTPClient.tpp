/**
 * @file
 * @brief MicroSat Asynchronous ZMTP Client Implementation
 *
 * @copyright Copyright (c) 2026 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#pragma once

#include "AsyncZMTPServer.h"
#include "log.h"

#include <cstring>

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
AsyncZMTPClient<SocketOut, SocketIn>::AsyncZMTPClient(AsyncClient* tcp_client,
                                                      AsyncZMTPServer<SocketOut, SocketIn>* server)
    : tcp_client_(tcp_client), server_(server), state_(GREETING_SIGNATURE),
      greeting_bytes_received_(0), handshake_bytes_received_(0) {

    init_greeting();
    std::memset(&incoming_greeting_, 0, sizeof(incoming_greeting_));
    std::memset(handshake_buffer_, 0, sizeof(handshake_buffer_));
}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
std::string AsyncZMTPClient<SocketOut, SocketIn>::getEndpoint() const {
    if(tcp_client_ && tcp_client_->connected()) {
        return std::string(tcp_client_->remoteIP().toString().c_str()) + ":" + std::to_string(tcp_client_->remotePort());
    }
    return "unknown";
}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn> void AsyncZMTPClient<SocketOut, SocketIn>::init_greeting() {
    // Signature: 0xFF + 8 padding bytes + 0x7F
    outgoing_greeting_.signature[0] = 0xFF;
    for(int i = 1; i < 8; i++) {
        outgoing_greeting_.signature[i] = 0x00;
    }
    outgoing_greeting_.signature[8] = 0x01;
    outgoing_greeting_.signature[9] = 0x7F;

    // Version: 3.0
    outgoing_greeting_.version[0] = 3;
    outgoing_greeting_.version[1] = 0;

    // Mechanism: "NULL" + padding
    std::memcpy(outgoing_greeting_.mechanism, "NULL", 4);
    std::memset(outgoing_greeting_.mechanism + 4, 0, 16);

    // As-server: 0x01 (we are server)
    outgoing_greeting_.as_server[0] = 0x01;

    // Filler: all zeros
    std::memset(outgoing_greeting_.filler, 0, sizeof(outgoing_greeting_.filler));
}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn> void AsyncZMTPClient<SocketOut, SocketIn>::startHandshake() {
    if(!tcp_client_ || !tcp_client_->connected()) {
        return;
    }

    // Send signature
    tcp_client_->write(reinterpret_cast<const char*>(outgoing_greeting_.signature), sizeof(outgoing_greeting_.signature));
}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
bool AsyncZMTPClient<SocketOut, SocketIn>::processHandshakeData(const uint8_t* data, size_t len) {

    size_t offset = 0;

    while(offset < len && state_ != CONNECTED && state_ != DISCONNECTED) {
        switch(state_) {
        case GREETING_SIGNATURE: {
            size_t needed = sizeof(incoming_greeting_.signature) - greeting_bytes_received_;
            size_t to_copy = std::min(needed, len - offset);
            std::memcpy(incoming_greeting_.signature + greeting_bytes_received_, data + offset, to_copy);
            greeting_bytes_received_ += to_copy;
            offset += to_copy;

            if(greeting_bytes_received_ == sizeof(incoming_greeting_.signature)) {
                // Verify signature
                if(std::memcmp(incoming_greeting_.signature, outgoing_greeting_.signature, 10) != 0) {
                    LOG(WARNING, "ZMTP", "Invalid signature from " + getEndpoint());
                    state_ = DISCONNECTED;
                    return false;
                }

                LOG(TRACE, "ZMTP", "Verified signature from " + getEndpoint());
                greeting_bytes_received_ = 0;
                advance_handshake();
            }
            break;
        }

        case GREETING_VERSION_MAJOR: {
            incoming_greeting_.version[0] = data[offset++];

            // Verify major version
            if(incoming_greeting_.version[0] != outgoing_greeting_.version[0]) {
                LOG(WARNING, "ZMTP", "Incompatible version from " + getEndpoint());
                state_ = DISCONNECTED;
                return false;
            }
            advance_handshake();
            break;
        }

        case GREETING_VERSION_MINOR: {
            incoming_greeting_.version[1] = data[offset++];
            LOG(TRACE, "ZMTP", "Verified version match from " + getEndpoint());
            advance_handshake();
            break;
        }

        case GREETING_MECHANISM: {
            size_t needed = sizeof(incoming_greeting_.mechanism) - greeting_bytes_received_;
            size_t to_copy = std::min(needed, len - offset);
            std::memcpy(incoming_greeting_.mechanism + greeting_bytes_received_, data + offset, to_copy);
            greeting_bytes_received_ += to_copy;
            offset += to_copy;

            if(greeting_bytes_received_ == sizeof(incoming_greeting_.mechanism)) {
                greeting_bytes_received_ = 0;
                advance_handshake();
            }
            break;
        }

        case GREETING_AS_SERVER: {
            incoming_greeting_.as_server[0] = data[offset++];
            advance_handshake();
            break;
        }

        case GREETING_FILLER: {
            size_t needed = sizeof(incoming_greeting_.filler) - greeting_bytes_received_;
            size_t to_copy = std::min(needed, len - offset);
            std::memcpy(incoming_greeting_.filler + greeting_bytes_received_, data + offset, to_copy);
            greeting_bytes_received_ += to_copy;
            offset += to_copy;

            if(greeting_bytes_received_ == sizeof(incoming_greeting_.filler)) {
                LOG(TRACE, "ZMTP", "Received complete greeting from " + getEndpoint());
                greeting_bytes_received_ = 0;

                // Send READY command
                if(!send_ready()) {
                    state_ = DISCONNECTED;
                    return false;
                }

                advance_handshake();
            }
            break;
        }

        case HANDSHAKE_READY: {
            // Accumulate READY command frame
            size_t to_copy = std::min(sizeof(handshake_buffer_) - handshake_bytes_received_, len - offset);
            std::memcpy(handshake_buffer_ + handshake_bytes_received_, data + offset, to_copy);
            handshake_bytes_received_ += to_copy;
            offset += to_copy;

            // Try to parse as frame
            if(handshake_bytes_received_ >= 2) {
                uint8_t flags = handshake_buffer_[0];
                size_t frame_size;
                size_t header_size;

                if(flags & ZMTP_FLAG_LONG) {
                    if(handshake_bytes_received_ < 9)
                        break;
                    uint64_t net_size;
                    std::memcpy(&net_size, handshake_buffer_ + 1, 8);
                    frame_size = static_cast<size_t>(ntohll(net_size));
                    header_size = 9;
                } else {
                    frame_size = handshake_buffer_[1];
                    header_size = 2;
                }

                // Check if we have the complete frame
                if(handshake_bytes_received_ >= header_size + frame_size) {
                    if(verify_ready()) {
                        state_ = CONNECTED;
                        LOG(INFO, "ZMTP", "Client " + getEndpoint() + " connected successfully");
                        server_->onClientConnected(this);

                        // After consuming the READY command, check if there's more data
                        size_t handshake_consumed = header_size + frame_size;
                        if(handshake_bytes_received_ > handshake_consumed) {
                            // We have extra data beyond the READY frame
                            size_t extra = handshake_bytes_received_ - handshake_consumed;
                            LOG(TRACE, "ZMTP", "Processing " + std::to_string(extra) + " remaining bytes after handshake");
                            processConnectedData(handshake_buffer_ + handshake_consumed, extra);
                        }

                        return true;
                    } else {
                        LOG(WARNING, "ZMTP", "Invalid READY command from " + getEndpoint());
                        state_ = DISCONNECTED;
                        return false;
                    }
                }
            }
            break;
        }

        default: return state_ == CONNECTED;
        }
    }

    return state_ == CONNECTED;
}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
void AsyncZMTPClient<SocketOut, SocketIn>::advance_handshake() {
    switch(state_) {
    case GREETING_SIGNATURE:
        state_ = GREETING_VERSION_MAJOR;
        // Send version
        tcp_client_->write(reinterpret_cast<const char*>(outgoing_greeting_.version), sizeof(outgoing_greeting_.version));
        break;
    case GREETING_VERSION_MAJOR: state_ = GREETING_VERSION_MINOR; break;
    case GREETING_VERSION_MINOR:
        state_ = GREETING_MECHANISM;
        // Send mechanism, as_server, and filler
        tcp_client_->write(reinterpret_cast<const char*>(outgoing_greeting_.mechanism),
                           sizeof(outgoing_greeting_.mechanism));
        tcp_client_->write(reinterpret_cast<const char*>(outgoing_greeting_.as_server),
                           sizeof(outgoing_greeting_.as_server));
        tcp_client_->write(reinterpret_cast<const char*>(outgoing_greeting_.filler), sizeof(outgoing_greeting_.filler));
        break;
    case GREETING_MECHANISM: state_ = GREETING_AS_SERVER; break;
    case GREETING_AS_SERVER: state_ = GREETING_FILLER; break;
    case GREETING_FILLER: state_ = HANDSHAKE_READY; break;
    default: break;
    }
}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn> bool AsyncZMTPClient<SocketOut, SocketIn>::send_ready() {
    const char* socket_str = socketTypeToString(SocketOut);
    size_t socket_len = socketTypeStringLength(SocketOut);

    // Build READY command
    // Command size (1) + "READY" (5) + property size (1) + "Socket-Type" (11)
    // + padding (3) + value size (1) + socket type (3-6)
    size_t total_size = 1 + 5 + 1 + 11 + 3 + 1 + socket_len;

    ZMTPFrame ready(ZMTP_FLAG_COMMAND, total_size);
    if(!ready.data) {
        return false;
    }

    size_t pos = 0;
    ready.data[pos++] = 5; // Command name size
    std::memcpy(ready.data + pos, "READY", 5);
    pos += 5;

    ready.data[pos++] = 11; // Property name size
    std::memcpy(ready.data + pos, "Socket-Type", 11);
    pos += 11;

    // Padding
    ready.data[pos++] = 0;
    ready.data[pos++] = 0;
    ready.data[pos++] = 0;

    ready.data[pos++] = static_cast<uint8_t>(socket_len); // Value size
    std::memcpy(ready.data + pos, socket_str, socket_len);

    LOG(TRACE, "LINK", "Sending ready command for socket type: " + std::string(socket_str));
    return ready.send(tcp_client_);
}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
bool AsyncZMTPClient<SocketOut, SocketIn>::verify_ready() {
    // Parse the handshake buffer
    uint8_t flags = handshake_buffer_[0];

    if(!(flags & ZMTP_FLAG_COMMAND)) {
        return false;
    }

    size_t header_size;
    size_t frame_size;

    if(flags & ZMTP_FLAG_LONG) {
        uint64_t net_size;
        std::memcpy(&net_size, handshake_buffer_ + 1, 8);
        frame_size = static_cast<size_t>(ntohll(net_size));
        header_size = 9;
    } else {
        frame_size = handshake_buffer_[1];
        header_size = 2;
    }

    if(frame_size < 22) {
        return false;
    }

    const char* data = reinterpret_cast<const char*>(handshake_buffer_ + header_size);

    // Verify command name
    if(data[0] != 5 || std::memcmp(data + 1, "READY", 5) != 0) {
        return false;
    }

    // Find Socket-Type property
    size_t pos = 6;
    while(pos < frame_size - 1) {
        uint8_t prop_size = static_cast<uint8_t>(data[pos++]);
        if(prop_size == 0)
            break;

        if(pos + prop_size > frame_size)
            break;

        if(prop_size == 11 && std::memcmp(data + pos, "Socket-Type", 11) == 0) {
            pos += 11;
            // Skip padding (up to 3 bytes of zeros)
            while(pos < frame_size && data[pos] == 0)
                pos++;

            if(pos >= frame_size)
                return false;

            uint8_t value_size = static_cast<uint8_t>(data[pos++]);
            if(pos + value_size > frame_size)
                return false;

            // Verify socket type
            LOG(TRACE, "LINK", "Received ready command with socket type: " + std::string(data + pos, value_size));
            return verifySocketType(data + pos, value_size, SocketIn);
        }

        pos += prop_size;
        // Skip padding and value
        while(pos < frame_size && data[pos] == 0)
            pos++;
        if(pos >= frame_size)
            break;
        uint8_t value_size = static_cast<uint8_t>(data[pos++]);
        pos += value_size;
    }

    return false;
}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
void AsyncZMTPClient<SocketOut, SocketIn>::processConnectedData(const uint8_t* data, size_t len) {

    LOG(TRACE, "LINK", "Processing incoming data with length " + std::to_string(len));
    if(state_ != CONNECTED) {
        return; // Don't process data if not connected
    }

    // Parser may return multiple frames from a single buffer
    // Keep parsing until no more complete frames are available
    size_t offset = 0;
    while(offset < len) {
        ZMTPFrame* frame = nullptr;
        size_t consumed = 0;

        // Parser will consume data incrementally
        if(frame_parser_.parse(data + offset, len - offset, &frame, consumed)) {
            if(frame) {
                LOG(TRACE,
                    "ZMTP",
                    "Frame parsed: flags=" + std::to_string(frame->flags) + " size=" + std::to_string(frame->size));
                // Pass frame to server (server takes ownership)
                server_->handleFrameReceived(this, frame);
            } else {
                // FIXME should not happen can probably remove.
            }
            offset += consumed;
            LOG(TRACE,
                "LINK",
                "Consumed " + std::to_string(consumed) + " bytes, offset " + std::to_string(offset) + ", len " +
                    std::to_string(len));
        } else {
            // No complete frame available yet, parser is waiting for more data
            LOG(TRACE,
                "ZMTP",
                "Parser needs more data, consumed=" + std::to_string(consumed) +
                    " remaining=" + std::to_string(len - offset));
            break;
        }
    }
}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
bool AsyncZMTPClient<SocketOut, SocketIn>::sendFrame(const ZMTPFrame& frame) {
    if(state_ != CONNECTED) {
        return false;
    }

    // Create a copy and send
    ZMTPFrame copy(frame.flags, frame.data, frame.size);
    return copy.send(tcp_client_);
}
