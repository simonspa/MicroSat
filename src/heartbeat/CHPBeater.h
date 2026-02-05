/**
 * @file
 * @brief CHP Heartbeat sender
 *
 * @copyright Copyright (c) 2024 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#pragma once

#include "zmtp/AsyncZMTPServer.h"
#include "zmtp/ZMTPFrame.h"
#include "zmtp/ZMTPTypes.h"

#include <array>
#include <set>
#include <stdint.h>
#include <string>

#define CHP_IDENTIFIER "CHP\x01"

/** Minimal interval between heartbeat messages */
#define CHP_MIN_INTERVAL 2UL

/** Default maximum interval between heartbeat messages */
#define CHP_MAX_INTERVAL 30UL

/** Load factor to scale CHP subscriber weight in interval scaling */
#define CHP_LOAD_FACTOR 4

/** Possible CHP message flags */
enum MessageFlags : uint8_t {
    NONE = 0x00,

    /** Indicating that the sender should not be allowed to depart, and an interrupt should be triggered */
    DENY_DEPARTURE = 0x01,

    /** Indicating that ERROR or SAFE states and missing heartbeats should trigger an interrupt */
    TRIGGER_INTERRUPT = 0x02,

    /** Indicating that the current run should me marked as degraded if this sender reports failure or disappears */
    MARK_DEGRADED = 0x04,

    /* Indicate a extrasystole message */
    IS_EXTRASYSTOLE = 0x80,
};

class CHPBeater : public AsyncZMTPServer<ZMTPSocketType::PUB, ZMTPSocketType::SUB> {
    using CHPClient = AsyncZMTPClient<ZMTPSocketType::PUB, ZMTPSocketType::SUB>;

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

    std::string getHostname() const { return host_name_; }

    void setMaxHeartbeatInterval(long unsigned int interval) { max_heartbeat_period_ = 1000 * interval; }
    void setRole();

    void send_extrasystole(uint8_t state_code);

protected:
    /* Override to update heartbeat interval */
    void onClientDisconnected(CHPClient* client) override;

    /* Override to update heartbeat interval */
    void onClientConnected(CHPClient* client) override;

    /* Override to handle subscription frames from SUB clients */
    void onFrameReceived(CHPClient* client, ZMTPFrame* frame) override;

private:
    void send_heartbeat(bool extrasystole);

    void recalculate_heartbeat_period();

    // Host name of this CHP publisher
    std::string host_name_ {};

    // Keep last state we had seen from FSM
    uint8_t current_state_code_ {0x10};

    // Keep track of heartbeats:
    long unsigned int last_heartbeat_sent_ {millis()};
    // FIXME allow configuration
    long unsigned int max_heartbeat_period_ {CHP_MAX_INTERVAL * 1000};
    long unsigned int heartbeat_period_ {CHP_MAX_INTERVAL * 1000};
};
