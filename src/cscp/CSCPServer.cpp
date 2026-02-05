/**
 * @file
 * @brief MicroSat CSCP Server implementation
 *
 * @copyright Copyright (c) 2024 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#include "CSCPServer.h"

#include "config/Configuration.h"
#include "log.h"

#include <MsgPack.h>
#include <TimeLib.h>

#include <utility>

CSCPServer::CSCPServer(const std::string& host_name)
    : AsyncZMTPServer<ZMTPSocketType::REP, ZMTPSocketType::REQ>(), canonical_name_(host_name) {}

void CSCPServer::onClientConnected(CSCPClient* client) {
    LOG(DEBUG, "CTRL", "Accepted new connection from client " + client->getName() + " at " + client->getEndpoint());
}

void CSCPServer::onClientDisconnected(CSCPClient* client) {
    LOG(DEBUG, "CTRL", "Disconnecting from client " + client->getName() + " at " + client->getEndpoint());
}

void CSCPServer::onMessageReceived(CSCPClient* client, std::vector<ZMTPFrame>& frames) {

    if(frames.size() < 3) {
        send_reply(client, MessageType::ERROR, "Invalid command message, less than three frames");
    }

    // Ignore delimiter frame
    // Read message header
    LOG(TRACE, "CTRL", "Received message header with flags " + std::to_string(frames[1].flags));
    // FIXME do we need to set the name?

    // Read message verb and unpack it
    MsgPack::Unpacker unpacker;
    int type {};
    MsgPack::str_t command;
    unpacker.feed((uint8_t*)frames[2].data, frames[2].size);
    unpacker.deserialize(type, command);

    // Decode message header
    if(type != (int)MessageType::REQUEST) {
        // We only handle requests - what to reply? required for ZMQ state
        LOG(WARNING, "CTRL", "Received message verb from client " + client->getName() + " that is not REQUEST type");
        send_reply(client, MessageType::ERROR, "Invalid message verb, expecting REQUEST");
        return;
    }

    LOG(DEBUG,
        "CTRL",
        "Received CSCP REQUEST message from client " + client->getName() + " with command " + command.c_str() +
            ", message flags " + std::to_string(frames[2].flags));

    // Transform to lower-case:
    std::transform(command.begin(), command.end(), command.begin(), ::tolower);

    // Check SNDMORE flag:
    Payload payload {};

    if(frames.size() == 4) {
        LOG(TRACE, "CTRL", "Message has payload:");

        // Let's decode the payload:
        unpacker.feed((uint8_t*)frames[3].data, frames[3].size);
        if(unpacker.isMap()) {
            Dictionary dict;
            if(unpacker.deserialize(dict)) {
                LOG(DEBUG, "CTRL", "Received payload dictionary with " + std::to_string(dict.size()) + " items");
                payload = dict;
            }
        } else if(unpacker.isStr()) {
            MsgPack::str_t run;
            if(unpacker.deserialize(run)) {
                LOG(DEBUG, "CTRL", "Received string as payload");
                payload = std::string(run.c_str());
            }
        } else {
            LOG(WARNING,
                "CTRL",
                "Received message payload via CSCP from client " + client->getName() + " that cannot be decoded");
            send_reply(client, MessageType::INCOMPLETE, "Failed to decode payload.");
            return;
        }
    }

    // Run callback for this command and then process the reply:
    auto [reply_type, reply_verb, reply_payload] = callback_(std::string(command.c_str()), payload);
    send_reply(client, reply_type, reply_verb, reply_payload);
}

void CSCPServer::send_reply(CSCPClient* client,
                            MessageType type,
                            const std::string& reply,
                            const std::optional<Payload>& payload) {

    std::vector<ZMTPFrame> message;

    // First frame: empty delimiter
    message.emplace_back(ZMTP_FLAG_MORE, 0);

    // Second frame: header, msgpack
    MsgPack::object::timespec timestamp {now(), static_cast<uint32_t>(millis() % 1000) * 1000000};

    // serialize to msgpack
    MsgPack::Packer header_packer;
    header_packer.serialize(
        CSCP_IDENTIFIER, canonical_name_.c_str(), timestamp, MsgPack::map_t<MsgPack::str_t, MsgPack::str_t> {});
    message.emplace_back(ZMTP_FLAG_MORE, (const char*)header_packer.data(), header_packer.size());

    // Third frame: verb
    MsgPack::Packer verb_packer;
    verb_packer.serialize((int)type, reply.c_str());
    message.emplace_back(0, (const char*)verb_packer.data(), verb_packer.size());

    if(payload.has_value()) {
        // SNDMORE flag is automatically set when using sendMessage

        // Fourth frame: payload

        const auto payload_val = payload.value();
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
            LOG(WARNING, "CTRL", "Could not serialize payload");
        }

        message.emplace_back(0, (const char*)payload_packer.data(), payload_packer.size());
    }

    // Send multi-frame message to this peer:
    sendMessage(client, message);
}
