/**
 * @file
 * @brief MicroSat CHP receiver implementation
 *
 * @copyright Copyright (c) 2024 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#include <utility>

#include "CHPBeater.h"
#include "CHPStethoscope.h"

#include "log.h"

#include <MsgPack.h>

CHPStethoscope::CHPStethoscope(std::function<void(const std::string&)> callback)
    : ZMTPSocket(Type::PUB, Type::SUB), callback_(callback) {}

bool CHPStethoscope::update() {

    // Loop over all clients
    for(byte i = 0; i < 16; i++) {
        if(clients_[i].active()) {

            // Check for pending heartbeats and update
            if(clients_[i].connected() && clients_[i].available()) {

                // Read heartbeat message
                ZMTPFrame msg_heartbeat = {0};
                msg_heartbeat.recv(&clients_[i]);
                LOG(TRACE,
                    "CHP",
                    "Received heartbeat frame from client " + clients_[i].getName() + " with ZMTP flags " +
                        std::to_string(msg_heartbeat.flags));
                print_msg(&msg_heartbeat);

                MsgPack::Unpacker unpacker;
                MsgPack::str_t identifier {};
                MsgPack::str_t host {};
                MsgPack::object::timespec timestamp {};
                uint8_t state {};
                uint8_t flags {};

                unpacker.feed((uint8_t*)msg_heartbeat.data, msg_heartbeat.size);
                unpacker.deserialize(identifier, host, timestamp, state, flags, heartbeat_period_[i]);
                LOG(TRACE,
                    "CHP",
                    "Deserialized heartbeat message state " + std::to_string(state) + ", flags " + std::to_string(flags) +
                        ", period " + std::to_string(heartbeat_period_[i]));

                if(!clients_[i].hasName()) {
                    clients_[i].setName(std::string(host.c_str()));
                }

                if(flags & MessageFlags::TRIGGER_INTERRUPT) {
                    LOG(TRACE, "CHP", "Remote flags indicate TRIGGER_INTERRUPT");

                    // We detected an ERROR or SAFE state - act immediately and go to SAFE mode
                    if(state == 0xF0 || state == 0xE0) {
                        const auto state_string = std::string(state == 0xF0 ? "ERROR" : "SAFE");
                        LOG(WARNING, "CHP", "Detected " + state_string + " state on client " + clients_[i].getName());
                        callback_("Detected " + state_string + " state on client " + clients_[i].getName());
                    }
                }

                LOG(DEBUG,
                    "CHP",
                    "Received heartbeat from client " + clients_[i].getName() + ", last period was " +
                        std::to_string(millis() - last_heartbeat_[i]));
                // Otherwise update things - we might use the remote timestamp
                // but on a microcontroller using millis() is so much easier, let's stick with this:
                lives_[i] = 3;
                last_heartbeat_[i] = millis();
                flags_[i] = MessageFlags(flags);
            }

            // Now check if we saw a missing heartbeat and subtract a life
            // FIXME millis rollover!
            if((millis() - last_heartbeat_[i]) > heartbeat_period_[i]) {
                lives_[i]--;
                LOG(DEBUG,
                    "CHP",
                    "Missed heartbeat from " + clients_[i].getName() + ", reduced lives to " + std::to_string(lives_[i]));
                // Update last heartbeat - the missing one:
                last_heartbeat_[i] = millis();
            }

            // If the remote has no lives anymore, it's gone and we should go into SAFE mode:
            if(lives_[i] <= 0) {
                LOG(DEBUG, "CHP", "Missed heartbeats from " + clients_[i].getName() + ", no lives left");
                clients_[i].stop();
                clients_[i] = ZMTPClient();
                callback_("No signs of life detected anymore from " + clients_[i].getName());
            }
        }
    }
    return true;
}

void CHPStethoscope::handle_subscriptions(bool depart, IPAddress addr, uint16_t port) {
    LOG(DEBUG,
        "CHP",
        "Processing heartbeat callback, message type " + std::string(depart ? "DEPART" : "OFFER") + ", client " +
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
        ZMTPFrame msg = {0, 1};
        msg.data[0] = 1;
        msg.send(&remote_satellite);
        LOG(DEBUG, "CHP", "Subscribed to client at " + remote_satellite.getEndpoint());

        // All seems fine, let's store it
        for(byte i = 0; i < 16; i++) {
            if(!clients_[i]) {
                clients_[i] = remote_satellite;
                lives_[i] = 3;
                // Add graceful initial heartbeat period:
                heartbeat_period_[i] = 30000;
                last_heartbeat_[i] = millis();
                flags_[i] = MessageFlags::NONE;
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
                // Oh-oh, this one shouldn't have gone!
                if(flags_[i] & MessageFlags::DENY_DEPARTURE) {
                    LOG(WARNING, "CHP", "Client " + clients_[i].getName() + " departed but requested DENY_DEPARTURE");
                    callback_("Client " + clients_[i].getName() + " departed but requested DENY_DEPARTURE");
                }

                clients_[i] = ZMTPClient();
                break;
            }
        }
    }
}
