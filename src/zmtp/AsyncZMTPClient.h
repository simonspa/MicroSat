/**
 * @file
 * @brief MicroSat Asynchronous ZMTP Client
 *
 * @copyright Copyright (c) 2026 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#pragma once

#include "ZMTPBaseClient.h"

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn> class AsyncZMTPServer;

/**
 * @brief Server-accepted ZMTP client.
 * @details This client is created by a ZMTP server which owns the connection. It represents a remote client connected to a
 * local server, where the server created the TCP connection and provides the socket. Uses the handshake logic from the base
 * client implementation.
 */
template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
class AsyncZMTPClient : public ZMTPBaseClient<SocketOut, SocketIn> {
public:
    template <ZMTPSocketType SO, ZMTPSocketType SI> friend class AsyncZMTPServer;

    /**
     * @brief Constructor
     * @details Takes a pointer to the AsyncClient and the AsyncZMTPServer to which the client connected
     *
     * @param tcp_client [description]
     * @param server [description]
     */
    explicit AsyncZMTPClient(AsyncClient* tcp_client, AsyncZMTPServer<SocketOut, SocketIn>* server);

    /**
     * @brief Accessor for the underlying AsyncClient of the TCP connection
     * @return Pointer to AsyncClient
     */
    AsyncClient* getTcpClient() const override { return tcp_client_; }

private:
    /* Callback for completed handshake */
    void onHandshakeComplete() override;

    /* Callback for data received after connecting */
    void onConnectedData(const uint8_t* data, size_t len) override;

    /* The underlying AsyncClient holding the TCP connection */
    AsyncClient* tcp_client_;

    /* Related AsyncZMTPServer */
    AsyncZMTPServer<SocketOut, SocketIn>* server_;
};

#include "AsyncZMTPClient.tpp"
