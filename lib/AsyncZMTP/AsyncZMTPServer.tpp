/**
 * @file
 * @brief MicroSat Asynchronous ZMTP Server Implementation
 *
 * @copyright Copyright (c) 2026 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#pragma once

#include <Arduino.h>
#include "log.h"

#include <algorithm>
#include <string>

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
AsyncZMTPServer<SocketOut, SocketIn>::AsyncZMTPServer(uint16_t port) : server_(nullptr), port_(port) {}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
AsyncZMTPServer<SocketOut, SocketIn>::AsyncZMTPServer()
    : server_(nullptr), port_(random(49152, 65535)) {}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn> AsyncZMTPServer<SocketOut, SocketIn>::~AsyncZMTPServer() {
    end();
}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn> bool AsyncZMTPServer<SocketOut, SocketIn>::begin() {
    if(server_) {
        return false; // Already started
    }

    server_ = new AsyncServer(port_);
    if(!server_) {
        LOG(CRITICAL, "LINK", "Failed to create AsyncServer");
        return false;
    }

    server_->onClient(
        [](void* arg, AsyncClient* tcp_client) {
            AsyncZMTPServer* server = static_cast<AsyncZMTPServer*>(arg);
            server->onNewClient(tcp_client);
        },
        this);
    server_->begin();

    LOG(INFO, "LINK", "Server started on port " + std::to_string(port_));
    return true;
}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn> void AsyncZMTPServer<SocketOut, SocketIn>::end() {
    if(!server_) {
        return;
    }

    // Disconnect all clients
    for(auto* client : clients_) {
        if(client->getTcpClient()) {
            client->getTcpClient()->close();
        }
        delete client;
    }
    clients_.clear();
    pending_messages_.clear();

    server_->end();
    delete server_;
    server_ = nullptr;

    LOG(INFO, "LINK", "Server stopped");
}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
void AsyncZMTPServer<SocketOut, SocketIn>::onNewClient(AsyncClient* tcp_client) {
    if(!tcp_client) {
        return;
    }

    // Create ZMTP client wrapper
    auto* client = new AsyncZMTPClient<SocketOut, SocketIn>(tcp_client, this);
    if(!client) {
        LOG(CRITICAL, "LINK", "Failed to create AsyncZMTPClient");
        tcp_client->close();
        return;
    }
    clients_.push_back(client);

    // Set up TCP callbacks - use client as arg
    tcp_client->onData(
        [](void* arg, AsyncClient* tcp_client, void* data, size_t len) {
            AsyncZMTPClient<SocketOut, SocketIn>* client = static_cast<AsyncZMTPClient<SocketOut, SocketIn>*>(arg);
            if(client && client->server_) {
                client->server_->onClientData(client, data, len);
            }
        },
        client);

    tcp_client->onDisconnect(
        [this](void* arg, AsyncClient* tcp_client) {
            AsyncZMTPClient<SocketOut, SocketIn>* client = static_cast<AsyncZMTPClient<SocketOut, SocketIn>*>(arg);
            if(client) {
                if(client->server_) {
                    client->server_->onClientDisconnect(client);
                }

                // Erase pending messages for this client
                pending_messages_.erase(client);
            }
        },
        client);

    tcp_client->onError(
        [](void* arg, AsyncClient* tcp_client, int8_t error) {
            // Treat error as disconnect
            AsyncZMTPClient<SocketOut, SocketIn>* client = static_cast<AsyncZMTPClient<SocketOut, SocketIn>*>(arg);
            if(client && client->server_) {
                client->server_->onClientDisconnect(client);
            }
        },
        client);

    LOG(TRACE, "ZMTP", "New client from " + client->getEndpoint());

    // Start handshake
    client->startHandshake();
}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
void AsyncZMTPServer<SocketOut, SocketIn>::onClientData(AsyncZMTPClient<SocketOut, SocketIn>* client,
                                                        void* data,
                                                        size_t len) {

    if(!client || !data || len == 0) {
        return;
    }

    const uint8_t* bytes = static_cast<const uint8_t*>(data);

    LOG(TRACE,
        "ZMTP",
        "Received " + std::to_string(len) + " bytes from client " + client->getEndpoint() + " in state " +
            std::to_string(client->state_));

    if(client->state_ != AsyncZMTPClient<SocketOut, SocketIn>::CONNECTED) {
        // Still in handshake
        bool success = client->processHandshakeData(bytes, len);

        // Only disconnect if handshake explicitly failed (not just incomplete)
        if(!success && client->state_ == AsyncZMTPClient<SocketOut, SocketIn>::DISCONNECTED) {
            // Handshake failed
            LOG(WARNING, "ZMTP", "Handshake failed for " + client->getEndpoint());
            if(client->getTcpClient() && client->getTcpClient()->connected()) {
                client->getTcpClient()->close();
            }
        } else if(client->state_ == AsyncZMTPClient<SocketOut, SocketIn>::CONNECTED) {
            // Handshake just completed
            LOG(TRACE, "ZMTP", "Handshake completed, client is now CONNECTED");
        }
    } else {
        // Connected, process frames
        LOG(TRACE, "LINK", "Processing client data");
        client->processConnectedData(bytes, len);
    }
}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
void AsyncZMTPServer<SocketOut, SocketIn>::onClientDisconnect(AsyncZMTPClient<SocketOut, SocketIn>* client) {

    if(!client) {
        return;
    }

    LOG(TRACE, "ZMTP", "Client disconnected: " + client->getEndpoint());

    // Call user callback if client was connected
    if(client->state_ == AsyncZMTPClient<SocketOut, SocketIn>::CONNECTED) {
        onClientDisconnected(client);
    }

    // Mark as disconnected to prevent further processing
    client->state_ = AsyncZMTPClient<SocketOut, SocketIn>::DISCONNECTED;

    // Remove from list and delete
    removeClient(client);
}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
void AsyncZMTPServer<SocketOut, SocketIn>::onFrameReceived(AsyncZMTPClient<SocketOut, SocketIn>* client, ZMTPFrame* frame) {

    if(!client || !frame) {
        if(frame)
            delete frame;
        return;
    }

    pending_messages_[client].push_back(std::move(*frame));

    // Check if message is complete (no MORE flag)
    if(!pending_messages_[client].back().hasMore()) {
        onMessageReceived(client, pending_messages_[client]);
        pending_messages_[client].clear();
    }

    delete frame;
}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
void AsyncZMTPServer<SocketOut, SocketIn>::handleFrameReceived(AsyncZMTPClient<SocketOut, SocketIn>* client,
                                                               ZMTPFrame* frame) {

    if(!client || !frame) {
        if(frame) {
            delete frame;
        }
        return;
    }

    // Check if client is still connected
    if(client->state_ != AsyncZMTPClient<SocketOut, SocketIn>::CONNECTED) {
        LOG(TRACE, "ZMTP", "Discarding frame from non-connected client " + client->getEndpoint());
        delete frame;
        return;
    }

    // Check frame size limit
    if(frame->size > ZMTP_DEFAULT_MAX_FRAME_SIZE) {
        LOG(WARNING,
            "ZMTP",
            "Frame too large from " + client->getEndpoint() + ": " + std::to_string(frame->size) + " bytes");
        delete frame;
        if(client->getTcpClient() && client->getTcpClient()->connected()) {
            client->getTcpClient()->close();
        }
        return;
    }

    // Pass to user callback
    onFrameReceived(client, frame);
}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
bool AsyncZMTPServer<SocketOut, SocketIn>::sendFrame(AsyncZMTPClient<SocketOut, SocketIn>* client, const ZMTPFrame& frame) {

    if(!client || !client->isConnected()) {
        return false;
    }

    return client->sendFrame(frame);
}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
bool AsyncZMTPServer<SocketOut, SocketIn>::sendMessage(AsyncZMTPClient<SocketOut, SocketIn>* client,
                                                       const std::vector<ZMTPFrame>& frames) {

    if(!client || !client->isConnected() || frames.empty()) {
        return false;
    }

    AsyncClient* tcp = client->getTcpClient();
    if(!tcp || !tcp->connected()) {
        return false;
    }

    // Calculate total size needed
    size_t total_size = 0;
    for(const auto& frame : frames) {
        size_t frame_overhead = 1 + (frame.size > 255 ? 8 : 1);
        total_size += frame_overhead + frame.size;
    }

    // Check if we have enough space
    if(tcp->space() < total_size) {
        return false;
    }

    // Add all frames to buffer
    for(size_t i = 0; i < frames.size(); i++) {
        ZMTPFrame copy(frames[i].flags, frames[i].data, frames[i].size);

        // Set MORE flag for all but last frame
        if(i < frames.size() - 1) {
            copy.setMore(true);
        } else {
            copy.setMore(false);
        }

        if(!copy.send(tcp)) {
            return false;
        }
    }

    return true;
}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
void AsyncZMTPServer<SocketOut, SocketIn>::broadcastFrame(const ZMTPFrame& frame) {
    for(auto* client : clients_) {
        if(client->isConnected()) {
            sendFrame(client, frame);
        }
    }
}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
void AsyncZMTPServer<SocketOut, SocketIn>::broadcastMessage(const std::vector<ZMTPFrame>& frames) {

    for(auto* client : clients_) {
        if(client->isConnected()) {
            sendMessage(client, frames);
        }
    }
}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
void AsyncZMTPServer<SocketOut, SocketIn>::removeClient(AsyncZMTPClient<SocketOut, SocketIn>* client) {

    auto it = std::find(clients_.begin(), clients_.end(), client);
    if(it != clients_.end()) {
        clients_.erase(it);
        delete client;
    }
}
