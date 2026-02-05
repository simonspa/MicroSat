/**
 * @file
 * @brief MicroSat Base class for Asynchronous ZMTP Clients
 *
 * @copyright Copyright (c) 2026 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#pragma once

#include <Arduino.h>
#include <string>

#if defined(ESP8266)
#include <ESPAsyncTCP.h>
#elif defined(ESP32)
#include <AsyncTCP.h>
#else
#error "Detected neither ESP8266 nor ESP32"
#endif

#include "log.h"
#include "ZMTPFrame.h"
#include "ZMTPFrameParser.h"

/**
 * @brief Client base class implementing the full ZMTP 3.0 NULL-mechanism handshake.
 * @details This class does not own an AsyncClient instance, but uses the one derived classes provide through the
 * getTcpClient() method. The handshake state machine calls three hooks at the points where server-side and client-side
 * behavior diverges:
 *
 *   getTcpClient()          – supply the socket for reading/writing
 *   onHandshakeComplete()   – first thing after state_ becomes CONNECTED
 *   onConnectedData()       – every chunk of post-handshake payload, including any bytes that trail the READY frame
 */
template <ZMTPSocketType SocketOut, ZMTPSocketType SocketIn> class ZMTPBaseClient {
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
     * @brief Start the handshake procedure
     */
    void startHandshake();

    /* Process incoming data during handshake */
    bool processHandshakeData(const uint8_t* data, size_t len);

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
     * @brief Get string representation of the client endpoint
     * @return Endpoint string
     */
    virtual std::string getEndpoint() const;

    bool hasName() const { return name_.empty(); }
    void setName(const std::string& name) { name_ = name; }
    const std::string& getName() const { return name_; }

    /**
     * @brief Obtain the underlying AsyncClient of the TCP connection
     * @details This is a purely virtual method that has to be implemented by derived classes to provide their underlying
     * TCP client for communication
     * @return Pointer to the AsyncClient of the TCP connection
     */
    virtual AsyncClient* getTcpClient() const = 0;

    // Mark as disconnected (used by AsyncZMTPServer on forced close)
    void markDisconnected() { state_ = DISCONNECTED; }

    /**
     * @brief Sending method for frames to this client
     *
     * @param frame ZMTP frame to be sent
     * @return True if sent successfully
     */
    bool sendFrame(const ZMTPFrame& frame);

    /**
     * @brief Callback for processing data after the connection has been established
     * @details Called with every byte-chunk that arrives after the CONNECTED state has been reached. This method is called
     * directly e.g. by the AsyncZMTPServer class. Also called internally by the base for data that trail the READY frame.
     *
     * @param data Pointer to the data memory
     * @param len Number of available bytes
     */
    virtual void onConnectedData(const uint8_t* data, size_t len) = 0;

protected:
    /**
     * @brief Protected constructor
     *
     * @param as_server  0x01 for server-accepted clients, 0x00 for outgoing.
     */
    explicit ZMTPBaseClient(uint8_t as_server);

    /* Default destructor */
    virtual ~ZMTPBaseClient() = default;

    /** Called once, immediately after the handshake succeeds. */
    virtual void onHandshakeComplete() = 0;

    /* Frame parser */
    ZMTPFrameParser frame_parser_;

    /* Current client state */
    State state_;

private:
    /* Initialize outgoing greeting */
    void init_greeting(uint8_t as_server);

    /* Transition to next handshake state */
    void advance_handshake();

    /* Send READY command */
    bool send_ready();

    /* Verify received READY command */
    bool verify_ready();

    /* Name of the client */
    std::string name_ {};

    /* Handshake states */
    zmtp_greeting_t outgoing_greeting_;
    zmtp_greeting_t incoming_greeting_;
    size_t greeting_bytes_received_;
    size_t handshake_bytes_received_;
    uint8_t handshake_buffer_[256];
};

#include "ZMTPBaseClient.tpp"
