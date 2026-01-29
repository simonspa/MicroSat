/**
 * @file
 * @brief MicroSat Asynchronous ZMTP Client
 *
 * @copyright Copyright (c) 2026 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#pragma once

#include "ZMTPFrame.h"
#include "ZMTPFrameParser.h"
#include "ZMTPTypes.h"

#if defined(ESP8266)
#include <ESPAsyncTCP.h>
#elif defined(ESP32)
#include <AsyncTCP.h>
#else
#error "Detected neither ESP8266 nor ESP32"
#endif

#include <cstdint>
#include <string>
#include <vector>

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn> class AsyncZMTPServer;

template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn> class AsyncZMTPClient {
public:
    /* Client state */
    enum State {
        GREETING_SIGNATURE,
        GREETING_VERSION_MAJOR,
        GREETING_VERSION_MINOR,
        GREETING_MECHANISM,
        GREETING_AS_SERVER,
        GREETING_FILLER,
        HANDSHAKE_READY,
        CONNECTED,
        DISCONNECTED
    };

    /**
     * @brief Constructor
     * @details Takes a pointer to the AsyncClient and the AsyncZMTPServer to which the client connected
     *
     * @param tcp_client [description]
     * @param server [description]
     */
    AsyncZMTPClient(AsyncClient* tcp_client, AsyncZMTPServer<SocketOut, SocketIn>* server);

    /* Default destructor */
    ~AsyncZMTPClient() = default;

    /**
     * @brief Get the satellite state
     * @details Will be either in greeting ceremony, connected or disconnected
     * @return Current state of the satellite
     */
    State getState() const { return state_; }

    /**
     * @brief Helper to check if the client is in connected state
     * @return True if connected
     */
    bool isConnected() const { return state_ == CONNECTED; }

    /**
     * @brief Accessor for the underlying AsyncClient
     * @return Pointer to AsyncClient
     */
    AsyncClient* getTcpClient() { return tcp_client_; }

    bool hasName() const { return name_.empty(); }
    void setName(const std::string& name) { name_ = name; }
    const std::string& getName() const { return name_; }

    /**
     * @brief Get string representation of the client endpoint
     * @return Endpoint string
     */
    std::string getEndpoint() const;

    /**
     * @brief Sending method for frames to this client
     *
     * @param frame ZMTP frame to be sent
     * @return True if sent successfully
     */
    bool sendFrame(const ZMTPFrame& frame);

    /**
     * @brief Start the handshake procedure
     */
    void startHandshake();

private:
    friend class AsyncZMTPServer<SocketOut, SocketIn>;

    /* Underlying AsyncLient */
    AsyncClient* tcp_client_;

    /* Related AsyncZMTPServer */
    AsyncZMTPServer<SocketOut, SocketIn>* server_;

    /* Current client state */
    State state_;

    /* Name of the client */
    std::string name_ {};

    /* Handshake states */
    zmtp_greeting_t outgoing_greeting_;
    zmtp_greeting_t incoming_greeting_;
    size_t greeting_bytes_received_;
    size_t handshake_bytes_received_;
    uint8_t handshake_buffer_[256];

    /* Frame parser */
    ZMTPFrameParser frame_parser_;

    /* Process incoming data during handshake */
    bool processHandshakeData(const uint8_t* data, size_t len);

    /* Process incoming data when connected */
    void processConnectedData(const uint8_t* data, size_t len);

    /* Send READY command */
    bool send_ready();

    /* Verify received READY command */
    bool verify_ready();

    /* Initialize outgoing greeting */
    void init_greeting();

    /* Transition to next handshake state */
    void advance_handshake();
};

#include "AsyncZMTPClient.tpp"
