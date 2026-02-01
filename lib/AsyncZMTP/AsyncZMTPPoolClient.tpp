/**
 * @file
 * @brief MicroSat ZMTP Pool Client Implementation
 *
 * @copyright Copyright (c) 2026 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#pragma once

#include "AsyncZMTPClientPool.h"
#include "AsyncZMTPPoolClient.h"

#include <cstring>
#include "log.h"

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
AsyncZMTPPoolClient<SocketOut, SocketIn>::AsyncZMTPPoolClient(IPAddress addr,
                                                              uint16_t port,
                                                              AsyncZMTPClientPool<SocketOut, SocketIn>* pool)
    : ZMTPBaseClient<SocketOut, SocketIn>(0x00), tcp_client_(nullptr), addr_(addr), port_(port), pool_(pool) {}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
AsyncZMTPPoolClient<SocketOut, SocketIn>::~AsyncZMTPPoolClient() {
    disconnect();
}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
std::string AsyncZMTPPoolClient<SocketOut, SocketIn>::getEndpoint() const {
    return std::string(addr_.toString().c_str()) + ":" + std::to_string(port_);
}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn> bool AsyncZMTPPoolClient<SocketOut, SocketIn>::connect() {
    if(tcp_client_ && tcp_client_->connected()) {
        return true;
    } else if(tcp_client_) {
        delete tcp_client_;
    }

    tcp_client_ = new AsyncClient();
    if(!tcp_client_) {
        LOG(CRITICAL, "LINK", "Failed to create AsyncClient for " + getEndpoint());
        return false;
    }

    tcp_client_->onConnect(&AsyncZMTPPoolClient::tcpOnConnect, this);
    tcp_client_->onDisconnect(&AsyncZMTPPoolClient::tcpOnDisconnect, this);
    tcp_client_->onData(&AsyncZMTPPoolClient::tcpOnData, this);
    tcp_client_->onError(&AsyncZMTPPoolClient::tcpOnError, this);

    if(!tcp_client_->connect(addr_, port_)) {
        LOG(WARNING, "LINK", "Failed to initiate TCP connection to " + getEndpoint());
        delete tcp_client_;
        tcp_client_ = nullptr;
        return false;
    }

    LOG(INFO, "LINK", "Connecting to " + getEndpoint());
    return true;
}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn> void AsyncZMTPPoolClient<SocketOut, SocketIn>::disconnect() {
    if(tcp_client_) {
        if(tcp_client_->connected()) {
            tcp_client_->close();
        }
        delete tcp_client_;
        tcp_client_ = nullptr;
    }
    this->markDisconnected();
}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
void AsyncZMTPPoolClient<SocketOut, SocketIn>::tcpOnConnect(void* arg, AsyncClient* /*client*/) {
    auto* self = static_cast<AsyncZMTPPoolClient*>(arg);
    if(!self) {
        return;
    }

    LOG(INFO, "LINK", "TCP connected to " + self->getEndpoint());
    self->startHandshake();
}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
void AsyncZMTPPoolClient<SocketOut, SocketIn>::tcpOnDisconnect(void* arg, AsyncClient* /*client*/) {
    auto* self = static_cast<AsyncZMTPPoolClient*>(arg);
    if(!self) {
        return;
    }

    LOG(INFO, "LINK", "TCP disconnected from " + self->getEndpoint());

    bool wasConnected = self->isConnected();
    self->markDisconnected();

    if(wasConnected && self->pool_) {
        self->pool_->onClientDisconnected(self);
    }
}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
void AsyncZMTPPoolClient<SocketOut, SocketIn>::tcpOnData(void* arg, AsyncClient* /*client*/, void* data, size_t len) {
    auto* self = static_cast<AsyncZMTPPoolClient*>(arg);
    if(!self || !data || len == 0) {
        return;
    }

    const uint8_t* bytes = static_cast<const uint8_t*>(data);

    if(!self->isConnected()) {
        // Still handshaking – feed the base state machine
        if(!self->processHandshakeData(bytes, len) &&
           self->getState() == ZMTPBaseClient<SocketOut, SocketIn>::DISCONNECTED) {

            LOG(WARNING, "LINK", "Handshake failed for " + self->getEndpoint());
            if(self->tcp_client_ && self->tcp_client_->connected()) {
                self->tcp_client_->close();
            }
        }
    } else {
        // Already connected – go straight to frame parsing
        self->onConnectedData(bytes, len);
    }
}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
void AsyncZMTPPoolClient<SocketOut, SocketIn>::tcpOnError(void* arg, AsyncClient* /*client*/, int8_t error) {
    auto* self = static_cast<AsyncZMTPPoolClient*>(arg);
    if(!self) {
        return;
    }

    LOG(WARNING, "LINK", "TCP error on " + self->getEndpoint() + ": " + std::to_string(error));
    if(self->tcp_client_ && self->tcp_client_->connected()) {
        // Close and disconnect the TCP connection
        self->tcp_client_->close();
    }
}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
void AsyncZMTPPoolClient<SocketOut, SocketIn>::onHandshakeComplete() {
    // Subscribe to all topics (empty topic = wildcard)
    sendSubscription(nullptr, 0);

    if(pool_) {
        pool_->onClientConnected(this);
    }
}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
void AsyncZMTPPoolClient<SocketOut, SocketIn>::onConnectedData(const uint8_t* data, size_t len) {
    if(this->getState() != ZMTPBaseClient<SocketOut, SocketIn>::CONNECTED) {
        return;
    }

    size_t offset = 0;
    while(offset < len) {
        ZMTPFrame* frame = nullptr;
        size_t consumed = 0;

        if(this->frame_parser_.parse(data + offset, len - offset, &frame, consumed)) {
            if(frame) {
                LOGS(TRACE,
                     "LINK",
                     "Frame parsed from " + getEndpoint() + ": flags=" + std::to_string(frame->flags) +
                         " size=" + std::to_string(frame->size));

                if(pool_) {
                    pool_->handleFrameReceived(this, frame);
                } else {
                    delete frame;
                }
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

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
bool AsyncZMTPPoolClient<SocketOut, SocketIn>::sendSubscription(const uint8_t* topic, size_t topic_len) {
    auto* tcp = getTcpClient();
    if(this->getState() != ZMTPBaseClient<SocketOut, SocketIn>::CONNECTED || !tcp || !tcp->connected()) {
        return false;
    }

    // Frame body: command-name-size (1) + "SUBSCRIBE" (9) + topic bytes
    size_t total_size = 1 + 9 + topic_len;

    ZMTPFrame subscribe(ZMTP_FLAG_COMMAND, total_size);
    if(!subscribe.data) {
        return false;
    }

    size_t pos = 0;
    // Add subscription command
    subscribe.data[pos++] = 9;
    std::memcpy(subscribe.data + pos, "SUBSCRIBE", 9);
    pos += 9;

    if(topic && topic_len > 0) {
        std::memcpy(subscribe.data + pos, topic, topic_len);
    }

    LOG(TRACE, "LINK", "Sending SUBSCRIBE (topic length " + std::to_string(topic_len) + ")");
    return subscribe.send(tcp);
}
