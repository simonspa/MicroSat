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

#include "log.h"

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
        return false;
    }
    // FIXME handle millis() rollover!

    // Send the heartbeat
    send_heartbeat();
    return true;
}

void CHPBeater::send_extrasystole(uint8_t state_code) {
    LOG(DEBUG, "CHP", "Received extrasystole request for code " + std::to_string((int)state_code));
    current_state_code_ = state_code;
    send_heartbeat();
}

void CHPBeater::handle_connect() {
    // Accept new clients as soon as they have sent their greeting
    auto new_client = query_clients();
    if(new_client) {
        for(byte i = 0; i < 16; i++) {
            if(!clients_[i]) {
                LOG(DEBUG,
                    "CHP",
                    "Accepted new connection from client" + std::to_string(i) + " at " +
                        std::string(new_client.remoteIP().toString().c_str()) + ":" +
                        std::to_string(new_client.remotePort()));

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
            LOG(DEBUG, "CHP", "Disconnecting from client " + std::to_string(i));

            clients_[i].stop();
            clients_active_[i] = false;
            clients_[i] = ZMTPClient();
        }
    }
}

void CHPBeater::handle_messages() {

    for(byte i = 0; i < 16; i++) {
        if(clients_[i] && clients_[i].connected() && clients_[i].available()) {

            // Read frame:
            zmtp_msg_t msg = {0};
            zmtp_recv(&clients_[i], &msg);
            LOG(TRACE, "CHP", "Received frame with flags " + std::to_string(msg.flags));
            print_msg(&msg);

            // Decode message - %d1 is subscribe, %d0 is unsubscribe
            if(msg.size == 1 && msg.data[0] == 1) {
                LOG(DEBUG, "CHP", "Client " + std::to_string(i) + " subscribed to heartbeats");
            }
        }
    }
}

void CHPBeater::send_heartbeat() {

    // Update our last sent timestamp - rather now than later...
    last_heartbeat_sent_ = millis();

    zmtp_msg_t msg_heartbeat {0};
    MsgPack::object::timespec timestamp {now(), static_cast<uint32_t>(millis() % 1000) * 1000000};

    // serialize to msgpack
    MsgPack::Packer heartbeat_packer;
    heartbeat_packer.serialize(CHP_IDENTIFIER, host_name_.c_str(), timestamp, current_state_code_, heartbeat_period_);
    memcpy(msg_heartbeat.data, heartbeat_packer.data(), heartbeat_packer.size());
    msg_heartbeat.size = heartbeat_packer.size();

    for(byte i = 0; i < 16; i++) {
        // Skip if we have no client:
        if(!clients_[i] || !clients_[i].connected()) {
            continue;
        }

        // Send message to this peer:
        zmtp_send(&clients_[i], &msg_heartbeat);

        LOG(DEBUG,
            "CHP",
            "Sent heartbeat with state " + std::to_string((int)current_state_code_) + " period " +
                std::to_string(heartbeat_period_) + " to client at " +
                std::string(clients_[i].remoteIP().toString().c_str()) + ":" + std::to_string(clients_[i].remotePort()) +
                ", time: " + std::to_string(last_heartbeat_sent_));
    }
}
