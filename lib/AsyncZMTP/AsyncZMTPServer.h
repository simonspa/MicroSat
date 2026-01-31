/**
 * @file
 * @brief MicroSat Asynchronous ZMTP Server
 *
 * @copyright Copyright (c) 2026 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#pragma once

#include "AsyncZMTPClient.h"
#include "ZMTPFrame.h"
#include "ZMTPTypes.h"

#if defined(ESP8266)
#include <ESPAsyncTCP.h>
#elif defined(ESP32)
#include <AsyncTCP.h>
#else
#error "Detected neither ESP8266 nor ESP32"
#endif

#include <functional>
#include <map>
#include <vector>

/**
 * @class AsyncZMTPServer
 * @brief Asynchronous server for ZMTPv3 communication
 */
template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn> class AsyncZMTPServer {
public:
    /**
     * @brief Constructor with explicit port
     * @param port Port to listen on
     */
    explicit AsyncZMTPServer(uint16_t port);

    /**
     * @brief Constructor with random port
     * @details This constructor will start listening on a randomly chosen ephemeral port
     */
    explicit AsyncZMTPServer();

    /* Destructor cleanly closing all client connections */
    virtual ~AsyncZMTPServer();

    /* Start the server */
    bool begin();

    /* Stop the server */
    void end();

    /**
     * @brief Obtain the port this server is listening on
     * @return Listening port
     */
    uint16_t getPort() const { return port_; }

    /**
     * @brief Get number of connected clients
     * @return Total client count
     */
    size_t getClientCount() const { return clients_.size(); }

protected:
    /**
     * @brief Callback for new clients that connected
     * @details This callback can be overridden by concrete server implementations to process new clients connecting
     *
     * @param client The newly connected client
     */
    virtual void onClientConnected(AsyncZMTPClient<SocketOut, SocketIn>* client) {}

    /**
     * @brief Callback for clients that disconnect
     * @details This callback can be overridden by concrete server implementations to process clients disconnecting.
     *
     * @param client The client disconnecting
     */
    virtual void onClientDisconnected(AsyncZMTPClient<SocketOut, SocketIn>* client) {}

    /**
     * @brief Callback for the reception of individual frames
     * @details This callback can be overridden by server implementations to receive data frame-by-frame. By default, this
     *          method accumulates frames with SNDMORE flags into messages, and calls the onMessageReceived callback to
     *          deliver all frames in one block.
     *
     * @param client Client this frame was received from
     * @param frame ZMTP frame received
     */
    virtual void onFrameReceived(AsyncZMTPClient<SocketOut, SocketIn>* client, ZMTPFrame* frame);

    /**
     * @brief Callback for the reception of multi-frame messages
     * @details This callback can be overridden by server implementations to receive data in full multi-frame messages.
     *
     * @param client Client this message was received from
     * @param frames Vector of ZMTP frames forming a full message
     */
    virtual void onMessageReceived(AsyncZMTPClient<SocketOut, SocketIn>* client, std::vector<ZMTPFrame>& frames) {}

    /**
     * @brief Send an individual ZMTP frame to one connected client
     *
     * @param client Target client
     * @param frame ZMTP frame to send
     *
     * @return Boolean indicating whether sending was successful or not
     */
    bool sendFrame(AsyncZMTPClient<SocketOut, SocketIn>* client, const ZMTPFrame& frame);

    /**
     * @brief Send a multi-frame message to one connected client
     *
     * @param client Target client
     * @param frames Vector of ZMTP frames forming one message
     *
     * @return Boolean indicating whether sending was successful or not
     */
    bool sendMessage(AsyncZMTPClient<SocketOut, SocketIn>* client, const std::vector<ZMTPFrame>& frames);

    /**
     * @brief Send an individual ZMTP frame to all connected clients
     *
     * @param frame ZMTP frame to send
     */
    void broadcastFrame(const ZMTPFrame& frame);

    /**
     * @brief Send a multi-frame message to all connected clients
     *
     * @param frames Vector of ZMTP frames forming one message
     */
    void broadcastMessage(const std::vector<ZMTPFrame>& frames);

private:
    friend class AsyncZMTPClient<SocketOut, SocketIn>;

    /* Asynchronous TCP server */
    AsyncServer* server_;

    /* Port used */
    uint16_t port_;

    /* List of active clients */
    std::vector<AsyncZMTPClient<SocketOut, SocketIn>*> clients_;

    /* Frame buffer for message building */
    std::map<AsyncZMTPClient<SocketOut, SocketIn>*, std::vector<ZMTPFrame>> pending_messages_;

    /* Internal handlers */
    void onNewClient(AsyncClient* tcp_client);
    void onClientData(AsyncZMTPClient<SocketOut, SocketIn>* client, void* data, size_t len);
    void onClientDisconnect(AsyncZMTPClient<SocketOut, SocketIn>* client);

    // Frame handling (called by AsyncZMTPClient)
    void handleFrameReceived(AsyncZMTPClient<SocketOut, SocketIn>* client, ZMTPFrame* frame);

    // Remove client
    void removeClient(AsyncZMTPClient<SocketOut, SocketIn>* client);
};

#include "AsyncZMTPServer.tpp"
