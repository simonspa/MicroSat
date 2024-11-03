/**
 * @file
 * @brief CHP heartbeat sender implementation
 *
 * @copyright Copyright (c) 2024 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#include <utility>

#include "CHPBeater.h"

#define DEBUGLOG_DEFAULT_LOG_LEVEL_DEBUG
#include <DebugLog.h>
#include <MsgPack.h>
#include <TimeLib.h>

CHPBeater::CHPBeater(const std::string& host_name) : ZMTPSocket(Type::SUB, Type::PUB), host_name_(host_name) {}

bool CHPBeater::update() {
    // Handshaking with new clients
    handle_connect();
    handle_disconnect();
    handle_messages();

    // Check if we need to send a heartbeat just now - send one every half period to be safe:
    if((millis() - last_heartbeat_sent_) < heartbeat_period_ / 2) {
        LOG_TRACE("No new heartbeat required yet.");
        return false;
    }
    // FIXME handle millis() rollover!

    // Send the heartbeat
    send_heartbeat();
    return true;
}

void CHPBeater::send_extrasystole(uint8_t state_code) {
    current_state_code_ = state_code;
    send_heartbeat();
}

void CHPBeater::handle_connect() {
    // Accept new clients as soon as they have sent their greeting
    auto new_client = query_clients();
    if(new_client) {
        for(byte i = 0; i < 16; i++) {
            if(!clients_[i]) {
                LOG_INFO(
                    "Accepted new connection from client", i, "at", new_client.remoteIP(), ":", new_client.remotePort());

                clients_[i] = new_client;
                clients_active_[i] = true;
                break;
            }
        }
    }
}

void CHPBeater::handle_disconnect() {
    // Stop any clients which disconnect
    // Unfortunately they seem to just vanish without requiring an explicit stopping. So we need another means to detect if
    // need to trigger log level recalculation - a boolean flag clients_active_
    for(byte i = 0; i < 16; i++) {
        if(clients_active_[i] && !clients_[i].connected()) {
            LOG_INFO("Disconnecting from client", i);

            clients_[i].stop();
            clients_active_[i] = false;
            clients_[i] = ZClient();
        }
    }
}

void CHPBeater::handle_messages() {

    for(byte i = 0; i < 16; i++) {
        if(clients_[i] && clients_[i].connected() && clients_[i].available()) {

            // Read frame:
            zmtp_msg_t msg = {0};
            zmtp_recv(&clients_[i], &msg);
            LOG_TRACE("Received frame with flags", msg.flags);
            print_msg(&msg);

            // Decode message - %d1 is subscribe, %d0 is unsubscribe
            if(msg.size == 1 && msg.data[0] == 1) {
                LOG_INFO("Client", i, "subscribed to heartbeats");
            }
        }
    }
}

void CHPBeater::send_heartbeat() {

    // Update our last sent timestamp - rather now than later...
    last_heartbeat_sent_ = millis();

    // First frame: empty delimiter
    zmtp_msg_t empty {0};
    empty.flags = '\x1'; // SNDMORE

    // Second frame: heartbeat
    zmtp_msg_t msg_heartbeat {0};
    MsgPack::object::timespec timestamp {now(), static_cast<uint32_t>(millis() % 1000) * 1000000};

    // serialize to msgpack
    MsgPack::Packer heartbeat_packer;
    heartbeat_packer.serialize(CHP_IDENTIFIER, host_name_.c_str(), timestamp, current_state_code_, heartbeat_period_);
    memcpy(msg_heartbeat.data, heartbeat_packer.data(), heartbeat_packer.size());
    msg_heartbeat.size = heartbeat_packer.size();
    msg_heartbeat.flags = '\x1'; // SNDMORE

    for(byte i = 0; i < 16; i++) {
        // Skip if we have no client:
        if(!clients_[i] || !clients_[i].connected()) {
            continue;
        }

        // Send multimessage to this peer:
        zmtp_send(&clients_[i], &empty);
        zmtp_send(&clients_[i], &msg_heartbeat);

        LOG_DEBUG("Sent heartbeat with state",
                  (int)current_state_code_,
                  "period",
                  heartbeat_period_,
                  "to client at",
                  clients_[i].remoteIP(),
                  ":",
                  clients_[i].remotePort(),
                  "time:",
                  last_heartbeat_sent_);
    }
}
