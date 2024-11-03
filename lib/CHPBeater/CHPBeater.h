/**
 * @file
 * @brief CHP Heartbeat sender
 *
 * @copyright Copyright (c) 2024 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#pragma once

#include "ZMTPSocket.h"

#include <array>
#include <set>
#include <stdint.h>
#include <string>

#define CHP_IDENTIFIER "CHP\x01"

class CHPBeater : public ZMTPSocket {
public:
    /**
     * \brief Constructor for a CHP Server (PUB socket)
     *
     * \param host_name Name of the CHP host
     */
    CHPBeater(const std::string& host_name = "");

    /**
     * \brief Updating of the CHP publisher
     * \details This method handles all connections and incoming messages and therefore needs to be called in every
     * iteration of the main program loop() function. It will register new clients and perform the ZMTP 3.0 handshake
     * with them, it will listen to incoming subscription messages from clients and update the subscription database
     * accordingly, and it will close orphaned client connection after disconnect and clear their subscriptions.
     *
     * \return Boolean indicating the success of the operation
     */
    bool update();

    bool begin() { return ZMTPSocket::begin(); }

    std::string getHostname() const { return host_name_; }

    void send_extrasystole(uint8_t state_code);

private:
    // Register new clients and perform handshake
    void handle_connect();
    // Handle all incoming request messages from clients
    void handle_messages();
    // Clean up after client disconnect
    void handle_disconnect();

    void send_heartbeat();

    // Host name of this CHP publisher
    std::string host_name_ {};

    // Keep last state we had seen from FSM
    uint8_t current_state_code_ {0x10};

    // Keep track of heartbeats:
    long unsigned int last_heartbeat_sent_ {millis()};
    long unsigned int heartbeat_period_ {10000};

    // List of clients for opened connections
    std::array<ZMTPClient, 16> clients_;
    std::array<bool, 16> clients_active_;
};
