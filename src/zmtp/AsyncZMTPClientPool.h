/**
 * @file
 * @brief MicroSat ZMTP Client Pool
 *
 * @copyright Copyright (c) 2026 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#pragma once

#include "AsyncZMTPPoolClient.h"
#include "ZMTPTypes.h"

#include <IPAddress.h>
#include <vector>

/**
 * @class AsyncZMTPClientPool
 * @brief Manages a pool of outgoing ZMTP SUB connections which connect to different server endpoints
 */
template <ZMTPSocketType SocketOut = ZMTPSocketType::SUB, ZMTPSocketType SocketIn = ZMTPSocketType::PUB>
class AsyncZMTPClientPool {
public:
    virtual ~AsyncZMTPClientPool();

    /**
     * \brief Callback for discovered servers to connect to with new client in the pool
     *
     * \param depart Flag whether the server just appeared or is departing
     * \param addr Remote endpoint address
     * \param port Remote endpoint port
     */
    void handle_subscriptions(bool depart, IPAddress addr, uint16_t port);

    /* Callbacks used by the pool clients */
    void onClientConnected(AsyncZMTPPoolClient<SocketOut, SocketIn>* client);
    void onClientDisconnected(AsyncZMTPPoolClient<SocketOut, SocketIn>* client);
    void handleFrameReceived(AsyncZMTPPoolClient<SocketOut, SocketIn>* client, ZMTPFrame* frame);

protected:
    /* Default constructor */
    AsyncZMTPClientPool() = default;

    /** Called once when a new client has connected and subscribed. */
    virtual void onConnected(IPAddress addr, uint16_t port) = 0;

    /** Called with every fully-assembled message. */
    virtual void onMessageReceived(IPAddress addr, uint16_t port, const std::vector<ZMTPFrame>& frames) = 0;

    /**
     * Called on DEPART, after the client has been disconnected but before
     * the entry is destroyed.
     */
    virtual void onDeparted(IPAddress addr, uint16_t port) = 0;

    /** Disconnect and remove a client.  Safe to call from update(). */
    void remove_client(IPAddress addr, uint16_t port);

    /** True if the pool currently holds an entry for this endpoint. */
    bool has_client(IPAddress addr, uint16_t port) const;

private:
    struct Entry {
        AsyncZMTPPoolClient<SocketOut, SocketIn>* client;
        std::vector<ZMTPFrame> pending_frames;
    };

    Entry* find_entry(IPAddress addr, uint16_t port);
    const Entry* find_entry(IPAddress addr, uint16_t port) const;
    Entry* find_entry(AsyncZMTPPoolClient<SocketOut, SocketIn>* client);

    std::vector<Entry*> entries_;
};

#include "AsyncZMTPClientPool.tpp"
