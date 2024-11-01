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

#define DEBUGLOG_DEFAULT_LOG_LEVEL_DEBUG
#include <DebugLog.h>
#include <MsgPack.h>

CHPStethoscope::CHPStethoscope(std::function<void(const std::string&)> callback)
    : ZMTPSocket(Type::PUB, Type::SUB), callback_(callback) {}

bool CHPStethoscope::update() {

    // Loop over all clients
    for(byte i = 0; i < 16; i++) {
        if(clients_[i]) {

            // Check for pending heartbeats and update
            if(clients_[i] && clients_[i].connected() && clients_[i].available()) {

                // Read delimiter frame:
                zmtp_msg_t msg_delimiter = {0};
                zmtp_recv(&clients_[i], &msg_delimiter);
                LOG_TRACE("Received delimiter frame with flags", msg_delimiter.flags);

                // Check that frame is empty and has SNDMORE flag
                if(msg_delimiter.size != 0 || (msg_delimiter.flags & 0x1) != 1) {
                    LOG_WARN("Delimiter frame from client", i, "is not empty or is missing SNDMORE flag - ignoring message");
                }

                // Read heartbeat message
                zmtp_msg_t msg_heartbeat = {0};
                zmtp_recv(&clients_[i], &msg_heartbeat);
                LOG_TRACE("Received heartbeat frame with flags", msg_heartbeat.flags);
                print_msg(&msg_heartbeat);

                MsgPack::Unpacker unpacker;
                MsgPack::str_t identifier {};
                MsgPack::str_t host {};
                MsgPack::object::timespec timestamp {};
                uint8_t state {};

                unpacker.feed((uint8_t*)msg_heartbeat.data, msg_heartbeat.size);
                unpacker.deserialize(identifier, host, timestamp, state, heartbeat_period_[i]);
                LOG_TRACE("Deserialized heartbeat message state", state, "and period", heartbeat_period_[i]);

                if(client_names_[i].empty()) {
                    client_names_[i] = std::string(host.c_str());
                }

                // We detected an ERROR state - act immediately and go to SAFE mode
                // FIXME state codes are hardcoded...
                if(state == 0xF0) {
                    LOG_WARN("Detected ERROR state on client at", clients_[i].remoteIP(), ":", clients_[i].remotePort());
                    callback_("Detected ERROR state on client " + client_names_[i]);
                }

                LOG_DEBUG("Received heartbeat from client at",
                          clients_[i].remoteIP(),
                          ":",
                          clients_[i].remotePort(),
                          "last period was",
                          (millis() - last_heartbeat_[i]));
                // Otherwise update things - we might use the remote timestamp
                // but on a microcontroller using millis() is so much easier, let's stick with this:
                lives_[i] = 3;
                last_heartbeat_[i] = millis();
            }

            // Now check if we saw a missing heartbeat and subtract a life
            // FIXME millis rollover!
            if((millis() - last_heartbeat_[i]) > heartbeat_period_[i]) {
                lives_[i]--;
                LOG_WARN("Client",
                         i,
                         "at",
                         clients_[i].remoteIP(),
                         ":",
                         clients_[i].remotePort(),
                         "lost a life,",
                         lives_[i],
                         "remaining");
                // Update last heartbeat - the missing one:
                last_heartbeat_[i] = millis();
            }

            // If the remote has no lives anymore, it's gone and we should go into SAFE mode:
            if(lives_[i] <= 0) {
                LOG_WARN("Client", i, "at", clients_[i].remoteIP(), ":", clients_[i].remotePort(), "is unresponsive");
                clients_[i].stop();
                clients_[i] = ZClient();
                // FIXME how do we recover? We would need to reconnect?
                callback_("Client " + client_names_[i] + " is unresponsive");
            }
        }
    }
    return true;
}

void CHPStethoscope::handle_subscriptions(bool depart, IPAddress addr, uint16_t port) {
    LOG_DEBUG("Processing heartbeat callback, message type", (depart ? "DEPART" : "OFFER"), "client", addr, ":", port);
    if(!depart) {
        // Check if we have this client already:
        for(byte i = 0; i < 16; i++) {
            if(clients_[i] && clients_[i].remoteIP() == addr && clients_[i].remotePort() == port) {
                LOG_DEBUG("Already established connection to this remote client");
                return;
            }
        }

        // Let's try to handshake:
        ZClient remote_satellite;
        remote_satellite.connect(addr, port);
        if(!perform_handshake(&remote_satellite)) {
            LOG_DEBUG("Handshake with remote client unsuccessful");
            return;
        }

        // Let's subscribe to heartbeats (empty topic):
        zmtp_msg_t msg = {0};
        msg.data[0] = 1;
        msg.size = 1;
        zmtp_send(&remote_satellite, &msg);
        LOG_INFO("Subscribed to client at", remote_satellite.remoteIP(), ":", remote_satellite.remotePort());

        // All seems fine, let's store it
        for(byte i = 0; i < 16; i++) {
            if(!clients_[i]) {
                clients_[i] = remote_satellite;
                lives_[i] = 3;
                // Add graceful initial heartbeat period:
                heartbeat_period_[i] = 30000;
                last_heartbeat_[i] = millis();
                LOG_DEBUG("Added new remote client to slot", i);
                break;
            }
        }
    } else {
        // Handle DEPART
        for(byte i = 0; i < 16; i++) {
            if(clients_[i] && clients_[i].remoteIP() == addr && clients_[i].remotePort() == port) {
                LOG_DEBUG("Terminating established connection with remote client");
                clients_[i].stop();
                clients_[i] = ZClient();
                client_names_[i] = std::string();
                break;
            }
        }
    }
}
