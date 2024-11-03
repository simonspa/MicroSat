/**
 * @file
 * @brief MicroSat CSCP Server implementation
 *
 * @copyright Copyright (c) 2024 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#include <utility>

#include "Configuration.h"
#include "CSCPServer.h"

#include "log.h"

#include <MsgPack.h>
#include <TimeLib.h>

CSCPServer::CSCPServer(const std::string& host_name) : ZMTPSocket(Type::REQ, Type::REP), host_name_(host_name) {}

bool CSCPServer::update() {
    // Handshaking with new clients
    handle_connect();
    handle_disconnect();

    return handle_messages();
}

void CSCPServer::handle_connect() {
    // Accept new clients as soon as they have sent their greeting
    auto new_client = query_clients();
    if(new_client) {
        for(byte i = 0; i < 8; i++) {
            if(!clients_[i]) {
                LOG(DEBUG,
                    "CSCP",
                    "Accepted new connection from client " + std::to_string(i) + " at " +
                        new_client.remoteIP().toString().c_str() + ":" + std::to_string(new_client.remotePort()));

                clients_[i] = new_client;
                clients_active_[i] = true;
                break;
            }
        }
    }
}

void CSCPServer::handle_disconnect() {
    // Stop any clients which disconnect
    // Unfortunately they seem to just vanish without requiring an explicit stopping. So we need another means to detect if
    // need to trigger log level recalculation - a boolean flag clients_active_
    for(byte i = 0; i < 8; i++) {
        if(clients_active_[i] && !clients_[i].connected()) {
            LOG(DEBUG, "CSCP", "Disconnecting from client " + std::to_string(i));

            clients_[i].stop();
            clients_active_[i] = false;
            clients_[i] = ZMTPClient();
        }
    }
}

bool CSCPServer::handle_messages() {
    bool saw_message = false;

    // Work with any client that wants something
    for(byte i = 0; i < 8; i++) {
        if(clients_[i] && clients_[i].connected() && clients_[i].available()) {
            saw_message = true;

            // Read delimiter frame:
            zmtp_msg_t msg_delimiter = {0};
            zmtp_recv(&clients_[i], &msg_delimiter);
            LOG(TRACE, "CSCP", "Received delimiter frame with flags " + std::to_string(msg_delimiter.flags));
            // Check that frame is empty and has SNDMORE flag
            if(msg_delimiter.size != 0 || (msg_delimiter.flags & 0x1) != 1) {
                LOG(WARNING,
                    "CSCP",
                    "Delimiter frame from client " + std::to_string(i) + " is not empty or is missing SNDMORE flag");
                send_reply(&clients_[i], MessageType::ERROR, "Invalid delimiter frame");
                continue;
            }
            // Read message header
            zmtp_msg_t msg_head = {0};
            zmtp_recv(&clients_[i], &msg_head);
            LOG(TRACE, "CSCP", "Received message header with flags " + std::to_string(msg_head.flags));
            print_msg(&msg_head);

            // Check for SNDMORE flag
            if((msg_head.flags & 0x1) != 1) {
                LOG(WARNING, "CSCP", "Received message header from client " + std::to_string(i) + " without SNDMORE flag");
                send_reply(&clients_[i], MessageType::ERROR, "Invalid header frame");
                continue;
            }

            // Read message verb and unpack it
            zmtp_msg_t msg_verb = {0};
            zmtp_recv(&clients_[i], &msg_verb);

            MsgPack::Unpacker unpacker;

            int type {};
            MsgPack::str_t command;
            unpacker.feed((uint8_t*)msg_verb.data, msg_verb.size);
            unpacker.deserialize(type, command);

            // Decode message header
            if(type != (int)MessageType::REQUEST) {
                // We only handle requests - what to reply? required for ZMQ state
                LOG(WARNING, "CSCP", "Received message verb from client " + std::to_string(i) + " that is not REQUEST type");
                send_reply(&clients_[i], MessageType::ERROR, "Invalid message verb, expecting REQUEST");
                continue;
            }

            LOG(DEBUG,
                "CSCP",
                "Received CSCP REQUEST message from client " + std::to_string(i) + " with command " + command.c_str() +
                    ", message flags " + std::to_string(msg_verb.flags));
            print_msg(&msg_verb);

            // Transform to lower-case:
            std::transform(command.begin(), command.end(), command.begin(), ::tolower);

            // Check SNDMORE flag:
            Payload payload {};
            if((msg_verb.flags & 0x1) == 1) {
                LOG(TRACE, "CSCP", "Message has payload:");
                zmtp_msg_t msg_payload = {0};
                zmtp_recv(&clients_[i], &msg_payload);
                print_msg(&msg_payload);

                // Let's decode the payload:
                unpacker.feed((uint8_t*)msg_payload.data, msg_payload.size);
                if(unpacker.isMap()) {
                    Dictionary dict;
                    if(unpacker.deserialize(dict)) {
                        LOG(DEBUG, "CSCP", "Received payload dictionary with " + std::to_string(dict.size()) + " items");
                        payload = dict;
                    }
                } else if(unpacker.isStr()) {
                    MsgPack::str_t run;
                    if(unpacker.deserialize(run)) {
                        LOG(DEBUG, "CSCP", "Received string as payload");
                        payload = std::string(run.c_str());
                    }
                } else {
                    LOG(WARNING,
                        "CSCP",
                        "Received message payload via CSCP from client " + std::to_string(i) + " that cannot be decoded");
                    send_reply(&clients_[i], MessageType::INCOMPLETE, "Failed to decode payload.");
                    return saw_message;
                }
            }

            // Run callback for this command and then process the reply:
            auto [reply_type, reply_verb, reply_payload] = callback_(std::string(command.c_str()), payload);
            send_reply(&clients_[i], reply_type, reply_verb, reply_payload);
        }
    }
    return saw_message;
}

// FIXME copies currently :/
void CSCPServer::send_reply(ZMTPClient* client, MessageType type, std::string reply, std::optional<Payload> payload) {

    // First frame: empty delimiter
    zmtp_msg_t empty {0};
    empty.flags = '\x1'; // SNDMORE

    // Second frame: header, msgpack
    zmtp_msg_t msg_header {0};
    MsgPack::object::timespec timestamp {now(), static_cast<uint32_t>(millis() % 1000) * 1000000};

    // serialize to msgpack
    MsgPack::Packer header_packer;
    header_packer.serialize(
        CSCP_IDENTIFIER, host_name_.c_str(), timestamp, MsgPack::map_t<MsgPack::str_t, MsgPack::str_t> {});
    memcpy(msg_header.data, header_packer.data(), header_packer.size());
    msg_header.size = header_packer.size();
    msg_header.flags = '\x1'; // SNDMORE

    // Third frame: verb
    zmtp_msg_t msg_verb {0};
    MsgPack::Packer verb_packer;
    verb_packer.serialize((int)type, reply.c_str());
    memcpy(msg_verb.data, verb_packer.data(), verb_packer.size());
    msg_verb.size = verb_packer.size();
    if(payload.has_value()) {
        msg_verb.flags = '\x1'; // SNDMORE
    }
    print_msg(&msg_verb);

    // Send multimessage to this peer:
    zmtp_send(client, &empty);
    zmtp_send(client, &msg_header);
    zmtp_send(client, &msg_verb);

    // Fourth frame: payload
    if(!payload.has_value()) {
        return;
    }

    const auto payload_val = payload.value();
    zmtp_msg_t msg_payload {0};
    MsgPack::Packer payload_packer;
    if(std::holds_alternative<Dictionary>(payload_val)) {
        payload_packer.serialize(std::get<Dictionary>(payload_val));
    } else if(std::holds_alternative<List>(payload_val)) {
        payload_packer.serialize(std::get<List>(payload_val));
    } else if(std::holds_alternative<Value>(payload_val)) {
        pack_value_msgpack(payload_packer, std::get<Value>(payload_val));
    } else if(std::holds_alternative<std::string>(payload_val)) {
        payload_packer.serialize(std::get<std::string>(payload_val).c_str());
    } else {
        LOG(WARNING, "CSCP", "Could not serialize payload");
    }
    memcpy(msg_payload.data, payload_packer.data(), payload_packer.size());
    msg_payload.size = payload_packer.size();
    zmtp_send(client, &msg_payload);
}
