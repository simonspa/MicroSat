/**
 * @file
 * @brief MicroSat CHP Receiver
 *
 * @copyright Copyright (c) 2024 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#pragma once

#include "CHIRPManager.h"
#include "CHPBeater.h"
#include "ZMTPSocket.h"

#include <array>
#include <set>
#include <stdint.h>
#include <string>

#include <NTPClient.h>

class CHPStethoscope : public ZMTPSocket {
public:
    /**
     * \brief Constructor for CHP Client handler (SUB sockets)
     */
    CHPStethoscope(std::function<void(const std::string&)> callback);

    /**
     * \brief Updating of the CHP subscribers
     *
     * \return Boolean indicating the success of the operation
     */
    bool update();

    bool begin() { return ZMTPSocket::begin(); }

    void handle_subscriptions(bool depart, IPAddress addr, uint16_t port);

private:
    // Keep track of lives & timeouts:
    std::array<int, 16> lives_;
    std::array<uint16_t, 16> heartbeat_period_;
    std::array<long unsigned int, 16> last_heartbeat_;
    std::array<uint8_t, 16> flags_;
    std::array<uint8_t, 16> state_;

    // Callback for FSM interrupt
    std::function<void(const std::string&)> callback_;

    // List of clients for opened connections
    std::array<ZMTPClient, 16> clients_;
};
