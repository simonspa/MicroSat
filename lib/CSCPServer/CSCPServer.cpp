#include <utility>

#include "CSCPServer.h"

#define DEBUGLOG_DEFAULT_LOG_LEVEL_DEBUG
#include <DebugLog.h>
#include <MsgPack.h>

CSCPServer::CSCPServer(const std::string& host_name, NTPClient* ntp_client)
    : ZMTPSocket(Type::REQ, Type::REP), host_name_(host_name), time_client_(ntp_client) {}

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
                LOG_INFO(
                    "Accepted new connection from client", i, "at", new_client.remoteIP(), ":", new_client.remotePort());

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
            LOG_INFO("Disconnecting from client", i);

            clients_[i].stop();
            clients_active_[i] = false;
            clients_[i] = ZClient();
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
            LOG_TRACE("Received delimiter frame with flags", msg_delimiter.flags);
            // Check that frame is empty and has SNDMORE flag
            if(msg_delimiter.size != 0 || (msg_delimiter.flags & 0x1) != 1) {
                LOG_WARN("Delimiter frame from client", i, "is not empty or is missing SNDMORE flag");
                send_reply(&clients_[i], MessageType::ERROR, "Invalid delimiter frame");
                continue;
            }
            // Read message header
            zmtp_msg_t msg_head = {0};
            zmtp_recv(&clients_[i], &msg_head);
            LOG_TRACE("Received message header with flags", msg_head.flags);
            print_msg(&msg_head);

            // Check for SNDMORE flag
            if((msg_head.flags & 0x1) != 1) {
                LOG_WARN("Received message header via CSCP from client", i, "without SNDMORE flag");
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
                LOG_WARN("Received message verb via CSCP from client", i, "that is not REQUEST type");
                send_reply(&clients_[i], MessageType::ERROR, "Invalid message verb, expecting REQUEST");
                continue;
            }

            LOG_DEBUG(
                "Received CSCP REQUEST message from client", i, "with command", command, "message flags", msg_verb.flags);
            print_msg(&msg_verb);

            // Transform to lower-case:
            std::transform(command.begin(), command.end(), command.begin(), ::tolower);

            // Check SNDMORE flag:
            std::map<std::string, int> payload;
            if((msg_verb.flags & 0x1) == 1) {
                LOG_DEBUG("Message has payload:");
                zmtp_msg_t msg_payload = {0};
                zmtp_recv(&clients_[i], &msg_payload);
                print_msg(&msg_payload);

                MsgPack::map_t<String, int> decoded_map;
                unpacker.feed((uint8_t*)msg_payload.data, msg_payload.size);
                if(!unpacker.deserialize(decoded_map)) {
                    LOG_WARN("Received message payload via CSCP from client", i, "that cannot be decoded");
                    send_reply(&clients_[i],
                               MessageType::INCOMPLETE,
                               "Failed to decode payload. This satellite handles only integer values.");
                    return saw_message;
                }

                // Get this thing onto a standard map - I'm sure there are better methods...
                for(const auto& item : decoded_map) {
                    payload[item.first.c_str()] = item.second;
                }
                LOG_DEBUG("Received payload with", payload.size(), "items");
            }

            // Run callback for this command and then process the reply:
            auto reply = callback_(std::string(command.c_str()), payload);
            send_reply(&clients_[i], reply.first, reply.second);
        }
    }
    return saw_message;
}

void CSCPServer::send_reply(ZClient* client, MessageType type, std::string reply) {

    // First frame: empty delimiter
    zmtp_msg_t empty {0};
    empty.flags = '\x1'; // SNDMORE

    // Second frame: header, msgpack
    zmtp_msg_t msg_header {0};
    MsgPack::object::timespec timestamp;
    if(time_client_) {
        timestamp = {time_client_->getEpochTime(), 0};
    } else {
        int64_t ts = millis();
        timestamp = {ts / 1000, static_cast<uint32_t>(ts % 1000) * 1000000};
    }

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
    LOG_TRACE("Prepared:", msg_verb.data);
    print_msg(&msg_verb);

    // Send multimessage to this peer:
    zmtp_send(client, &empty);
    zmtp_send(client, &msg_header);
    zmtp_send(client, &msg_verb);
}
