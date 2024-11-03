/**
 * @file
 * @brief MicroSat CHP receiver implementation
 *
 * @copyright Copyright (c) 2024 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#include <utility>

#include "CHPStethoscope.h"

#include "log.h"

#include <MsgPack.h>

CHPStethoscope::CHPStethoscope(std::function<void(const std::string&)> callback)
    : ZMTPSocket(Type::PUB, Type::SUB), callback_(callback) {}

bool CHPStethoscope::update() {

    // Loop over all clients
    for(byte i = 0; i < 16; i++) {
        if(clients_[i]) {

            // Check for pending heartbeats and update
            if(clients_[i] && clients_[i].connected() && clients_[i].available()) {

                // Read heartbeat message
                zmtp_msg_t msg_heartbeat = {0};
                zmtp_recv(&clients_[i], &msg_heartbeat);
                LOG(TRACE,
                    "CHP",
                    "Received heartbeat frame from client " + std::to_string(i) + " with flags " +
                        std::to_string(msg_heartbeat.flags));
                print_msg(&msg_heartbeat);

                MsgPack::Unpacker unpacker;
                MsgPack::str_t identifier {};
                MsgPack::str_t host {};
                MsgPack::object::timespec timestamp {};
                uint8_t state {};

                unpacker.feed((uint8_t*)msg_heartbeat.data, msg_heartbeat.size);
                unpacker.deserialize(identifier, host, timestamp, state, heartbeat_period_[i]);
                LOG(TRACE,
                    "CHP",
                    "Deserialized heartbeat message state " + std::to_string(state) + " and period " +
                        std::to_string(heartbeat_period_[i]));

                if(client_names_[i].empty()) {
                    client_names_[i] = std::string(host.c_str());
                }

                // We detected an ERROR state - act immediately and go to SAFE mode
                // FIXME state codes are hardcoded...
                if(state == 0xF0) {
                    LOG(WARNING, "CHP", "Detected ERROR state on client " + client_names_[i]);
                    callback_("Detected ERROR state on client " + client_names_[i]);
                }

                LOG(DEBUG,
                    "CHP",
                    "Received heartbeat from client " + client_names_[i] + ", last period was " +
                        std::to_string(millis() - last_heartbeat_[i]));
                // Otherwise update things - we might use the remote timestamp
                // but on a microcontroller using millis() is so much easier, let's stick with this:
                lives_[i] = 3;
                last_heartbeat_[i] = millis();
            }

            // Now check if we saw a missing heartbeat and subtract a life
            // FIXME millis rollover!
            if((millis() - last_heartbeat_[i]) > heartbeat_period_[i]) {
                lives_[i]--;
                LOG(WARNING,
                    "CHP",
                    "Client " + client_names_[i] + " lost a life, " + std::to_string(lives_[i]) + "remaining");
                // Update last heartbeat - the missing one:
                last_heartbeat_[i] = millis();
            }

            // If the remote has no lives anymore, it's gone and we should go into SAFE mode:
            if(lives_[i] <= 0) {
                LOG(WARNING, "CHP", "Client " + client_names_[i] + " is unresponsive");
                clients_[i].stop();
                clients_[i] = ZMTPClient();
                // FIXME how do we recover? We would need to reconnect?
                callback_("Client " + client_names_[i] + " is unresponsive");
            }
        }
    }
    return true;
}

void CHPStethoscope::handle_subscriptions(bool depart, IPAddress addr, uint16_t port) {
    LOG(DEBUG,
        "CHP",
        "Processing heartbeat callback, message type" + std::string(depart ? "DEPART" : "OFFER") + ", client " +
            std::string(addr.toString().c_str()) + ":" + std::to_string(port));
    if(!depart) {
        // Check if we have this client already:
        for(byte i = 0; i < 16; i++) {
            if(clients_[i] && clients_[i].remoteIP() == addr && clients_[i].remotePort() == port) {
                LOG(DEBUG, "CHP", "Already established connection to this remote client");
                return;
            }
        }

        // Let's try to handshake:
        ZMTPClient remote_satellite;
        remote_satellite.connect(addr, port);
        if(!perform_handshake(&remote_satellite)) {
            LOG(DEBUG, "CHP", "Handshake with remote client unsuccessful");
            return;
        }

        // Let's subscribe to heartbeats (empty topic):
        zmtp_msg_t msg = {0};
        msg.data[0] = 1;
        msg.size = 1;
        zmtp_send(&remote_satellite, &msg);
        LOG(DEBUG,
            "CHP",
            "Subscribed to client at " + std::string(remote_satellite.remoteIP().toString().c_str()) + ":" +
                std::to_string(remote_satellite.remotePort()));

        // All seems fine, let's store it
        for(byte i = 0; i < 16; i++) {
            if(!clients_[i]) {
                clients_[i] = remote_satellite;
                lives_[i] = 3;
                // Add graceful initial heartbeat period:
                heartbeat_period_[i] = 30000;
                last_heartbeat_[i] = millis();
                LOG(DEBUG, "CHP", "Added new remote client to slot " + std::to_string(i));
                break;
            }
        }
    } else {
        // Handle DEPART
        for(byte i = 0; i < 16; i++) {
            if(clients_[i] && clients_[i].remoteIP() == addr && clients_[i].remotePort() == port) {
                LOG(DEBUG, "CHP", "Terminating established connection with remote client");
                clients_[i].stop();
                clients_[i] = ZMTPClient();
                client_names_[i] = std::string();
                break;
            }
        }
    }
}
