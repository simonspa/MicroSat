/**
 * @file
 * @brief MicroSat ZMTP Client Pool Implementation
 *
 * @copyright Copyright (c) 2026 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#pragma once

#include <algorithm>
#include "AsyncZMTPClientPool.h"
#include "log.h"

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
AsyncZMTPClientPool<SocketOut, SocketIn>::~AsyncZMTPClientPool() {
    for(auto* entry : entries_) {
        entry->client->disconnect();
        delete entry->client;
        delete entry;
    }
    entries_.clear();
}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
void AsyncZMTPClientPool<SocketOut, SocketIn>::handle_subscriptions(bool depart, IPAddress addr, uint16_t port) {
    if(depart) {
        Entry* entry = find_entry(addr, port);
        if(!entry) {
            return;
        }

        LOG(INFO, "LINK", "Server departing: " + entry->client->getEndpoint());
        entry->client->disconnect();

        onDeparted(addr, port);

        auto it = std::find(entries_.begin(), entries_.end(), entry);
        if(it != entries_.end()) {
            entries_.erase(it);
        }

        delete entry->client;
        delete entry;
        return;
    }

    // Check if this server is known already
    if(find_entry(addr, port)) {
        LOG(TRACE, "LINK", "Server already known: " + std::string(addr.toString().c_str()) + ":" + std::to_string(port));
        return;
    }

    // Create new pool client
    auto* client = new AsyncZMTPPoolClient<SocketOut, SocketIn>(addr, port, this);
    if(!client) {
        LOG(CRITICAL, "LINK", "Failed to allocate AsyncZMTPPoolClient");
        return;
    }

    auto* entry = new Entry();
    if(!entry) {
        LOG(CRITICAL, "LINK", "Failed to allocate pool Entry");
        delete client;
        return;
    }

    entry->client = client;
    entries_.push_back(entry);

    LOG(INFO, "LINK", "New server discovered: " + client->getEndpoint());

    if(!client->connect()) {
        LOG(WARNING, "LINK", "Failed to connect to " + client->getEndpoint());
    }
}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
void AsyncZMTPClientPool<SocketOut, SocketIn>::onClientConnected(AsyncZMTPPoolClient<SocketOut, SocketIn>* client) {

    auto* entry = find_entry(client);
    if(!entry) {
        return;
    }

    LOG(INFO, "LINK", "Pool client connected: " + client->getEndpoint());
    onConnected(client->getAddress(), client->getPort());
}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
void AsyncZMTPClientPool<SocketOut, SocketIn>::onClientDisconnected(AsyncZMTPPoolClient<SocketOut, SocketIn>* client) {

    auto* entry = find_entry(client);
    if(!entry) {
        return;
    }

    LOG(INFO, "LINK", "Pool client disconnected: " + client->getEndpoint());
    entry->pending_frames.clear();
}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
void AsyncZMTPClientPool<SocketOut, SocketIn>::handleFrameReceived(AsyncZMTPPoolClient<SocketOut, SocketIn>* client,
                                                                   ZMTPFrame* frame) {

    if(!frame) {
        return;
    }

    auto* entry = find_entry(client);
    if(!entry) {
        delete frame;
        return;
    }

    // Accumulate frames belonging to one logical message
    entry->pending_frames.push_back(std::move(*frame));
    delete frame;

    // Message is complete when the last frame carries no MORE flag
    if(!entry->pending_frames.back().hasMore()) {
        onMessageReceived(client->getAddress(), client->getPort(), entry->pending_frames);
        entry->pending_frames.clear();
    }
}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
void AsyncZMTPClientPool<SocketOut, SocketIn>::remove_client(IPAddress addr, uint16_t port) {
    Entry* entry = find_entry(addr, port);
    if(!entry) {
        return;
    }

    LOG(INFO, "LINK", "Removing client: " + entry->client->getEndpoint());
    entry->client->disconnect();

    auto it = std::find(entries_.begin(), entries_.end(), entry);
    if(it != entries_.end()) {
        entries_.erase(it);
    }

    delete entry->client;
    delete entry;
}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
bool AsyncZMTPClientPool<SocketOut, SocketIn>::has_client(IPAddress addr, uint16_t port) const {
    return find_entry(addr, port) != nullptr;
}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
typename AsyncZMTPClientPool<SocketOut, SocketIn>::Entry*
AsyncZMTPClientPool<SocketOut, SocketIn>::find_entry(IPAddress addr, uint16_t port) {
    for(auto* entry : entries_) {
        if(entry->client->getAddress() == addr && entry->client->getPort() == port) {
            return entry;
        }
    }
    return nullptr;
}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
const typename AsyncZMTPClientPool<SocketOut, SocketIn>::Entry*
AsyncZMTPClientPool<SocketOut, SocketIn>::find_entry(IPAddress addr, uint16_t port) const {
    for(const auto* entry : entries_) {
        if(entry->client->getAddress() == addr && entry->client->getPort() == port) {
            return entry;
        }
    }
    return nullptr;
}

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
typename AsyncZMTPClientPool<SocketOut, SocketIn>::Entry*
AsyncZMTPClientPool<SocketOut, SocketIn>::find_entry(AsyncZMTPPoolClient<SocketOut, SocketIn>* client) {
    for(auto* entry : entries_) {
        if(entry->client == client) {
            return entry;
        }
    }
    return nullptr;
}
