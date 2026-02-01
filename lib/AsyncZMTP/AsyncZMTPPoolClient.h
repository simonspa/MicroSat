/**
 * @file
 * @brief MicroSat ZMTP Pool Client
 *
 * @copyright Copyright (c) 2026 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#pragma once

#include <IPAddress.h>
#include "ZMTPBaseClient.h"

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn> class AsyncZMTPClientPool;

/**
 * @brief Pool-initiated ZMTP client for outgoing connections
 * @details Unlike the server-initiated client, this class owns its AsyncClient instance. The connection is established with
 * the connect() method, and torn down in disconnect(). All TCP callbacks are private static methods that forward into
 * the ZMTPBaseClient handshake mechanism and into onConnectedData().
 */
template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn>
class AsyncZMTPPoolClient : public ZMTPBaseClient<SocketOut, SocketIn> {
public:
    /**
     * @brief Constructor for a pool client
     *
     * @param addr Target server address to connect to
     * @param port Target server port to connect to
     * @param pool Pointer to the pool this client belongs to
     */
    AsyncZMTPPoolClient(IPAddress addr, uint16_t port, AsyncZMTPClientPool<SocketOut, SocketIn>* pool);

    /* Custom destructor calling disconnect() */
    ~AsyncZMTPPoolClient() override;

    /* Allocate the AsyncClient and initiate TCP connect. */
    bool connect();

    /* Close and delete the owned AsyncClient. */
    void disconnect();

    /**
     * @brief Accessor for the underlying AsyncClient of the TCP connection
     * @return Pointer to AsyncClient
     */
    AsyncClient* getTcpClient() const override { return tcp_client_; }

    /**
     * @brief Get string representation of the client endpoint
     * @details Endpoint is known at construction, no need to query the socket.
     * @return Endpoint string
     */
    std::string getEndpoint() const override;

    /* Return endpoint address */
    IPAddress getAddress() const { return addr_; }

    /* Return endpoint port */
    uint16_t getPort() const { return port_; }

private:
    /* Callback for completed handshake */
    void onHandshakeComplete() override;

    /* Callback for data received after connecting */
    void onConnectedData(const uint8_t* data, size_t len) override;

    /* Method to send subscription to remote server */
    bool sendSubscription(const uint8_t* topic, size_t topic_len);

    /* Static callbacks for TCP data reception */
    static void tcpOnConnect(void* arg, AsyncClient* client);
    static void tcpOnDisconnect(void* arg, AsyncClient* client);
    static void tcpOnData(void* arg, AsyncClient* client, void* data, size_t len);
    static void tcpOnError(void* arg, AsyncClient* client, int8_t error);

    /* The underlying AsyncClient holding the TCP connection, owned by this class */
    AsyncClient* tcp_client_;

    /* Endpoint address and port */
    IPAddress addr_;
    uint16_t port_;

    /* Pool this client belongs to */
    AsyncZMTPClientPool<SocketOut, SocketIn>* pool_;
};

#include "AsyncZMTPPoolClient.tpp"
