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

    // Recalculate heartbeat period, valid for the heartbeat after this one, but announce new period now:
    recalculate_heartbeat_period();

    // Send the heartbeat
    send_heartbeat(false);
    return true;
}

void CHPBeater::send_extrasystole(uint8_t state_code) {
    LOG(DEBUG, "LINK", "Received extrasystole request for code " + std::to_string((int)state_code));
    current_state_code_ = state_code;
    send_heartbeat(true);
}

void CHPBeater::recalculate_heartbeat_period() {
    const auto sub = std::max(active_clients_, static_cast<uint8_t>(1)) - 1;
    auto new_heartbeat_period =
        std::min(max_heartbeat_period_,
                 std::max(CHP_MIN_INTERVAL * 1000,
                          static_cast<long unsigned int>(CHP_MIN_INTERVAL * 1000 * std::sqrt(sub) * CHP_LOAD_FACTOR)));

    if(new_heartbeat_period != heartbeat_period_) {
        heartbeat_period_ = new_heartbeat_period;
        LOG(DEBUG, "LINK", "Recalculated heartbeat interval to " + std::to_string(heartbeat_period_) + "ms");
    }
}

void CHPBeater::handle_connect() {
    // Accept new clients as soon as they have sent their greeting
    auto new_client = query_clients();
    if(new_client) {
        for(byte i = 0; i < 16; i++) {
            if(!clients_[i]) {
                LOG(DEBUG, "LINK", "Accepted new connection from client " + new_client.getName());

                clients_[i] = new_client;
                active_clients_++;
                break;
            }
        }
    }
}

void CHPBeater::handle_disconnect() {
    // Stop any clients which disconnect
    for(byte i = 0; i < 16; i++) {
        if(clients_[i].disconnected()) {
            LOG(DEBUG, "LINK", "Disconnecting from client " + clients_[i].getName());

            clients_[i].stop();
            clients_[i] = ZMTPClient();
            active_clients_--;
        }
    }
}

void CHPBeater::handle_messages() {

    for(byte i = 0; i < 16; i++) {
        if(clients_[i].connected() && clients_[i].available()) {

            // Read frame:
            ZMTPFrame msg = {0};
            msg.recv(&clients_[i]);
            LOG(TRACE, "LINK", "Received frame with flags " + std::to_string(msg.flags));
            print_msg(&msg);

            // Decode message - %d1 is subscribe, %d0 is unsubscribe
            if(msg.size == 1 && msg.data[0] == 1) {
                LOG(DEBUG, "LINK", "Client " + clients_[i].getName() + " subscribed to heartbeats");
            }
        }
    }
}

void CHPBeater::send_heartbeat(bool extrasystole) {

    // Update our last sent timestamp - rather now than later...
    last_heartbeat_sent_ = millis();

    MsgPack::object::timespec timestamp {now(), static_cast<uint32_t>(millis() % 1000) * 1000000};

    auto flags = (extrasystole ? MessageFlags::IS_EXTRASYSTOLE : MessageFlags::NONE);

    // serialize to msgpack
    MsgPack::Packer heartbeat_packer;
    heartbeat_packer.serialize(
        CHP_IDENTIFIER, host_name_.c_str(), timestamp, current_state_code_, static_cast<uint8_t>(flags), heartbeat_period_);
    ZMTPFrame msg_heartbeat {0, heartbeat_packer.size(), (const char*)heartbeat_packer.data()};

    for(byte i = 0; i < 16; i++) {
        // Skip if we have no client:
        if(!clients_[i].active() || !clients_[i].connected()) {
            continue;
        }

        // Send message to this peer:
        msg_heartbeat.send(&clients_[i]);

        LOG(DEBUG,
            "LINK",
            "Sent heartbeat with state " + std::to_string((int)current_state_code_) + " period " +
                std::to_string(heartbeat_period_) + " to client " + clients_[i].getName() +
                ", time: " + std::to_string(last_heartbeat_sent_));
    }
}
