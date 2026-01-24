/**
 * @file
 * @brief MicroSat CMDP Publisher implementation
 *
 * @copyright Copyright (c) 2024 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#include <TimeLib.h>
#include <utility>

#include "CMDPPublisher.h"
#include "log.h"

#include <MsgPack.h>

CMDPPublisher::CMDPPublisher(const std::string& host_name) : ZMTPSocket(Type::SUB, Type::PUB), host_name_(host_name) {}

CMDPPublisher& CMDPPublisher::getInstanceImpl(const std::string& host_name) {
    static CMDPPublisher instance {host_name};
    ASSERT(!instance.host_name_.empty());
    return instance;
}

void CMDPPublisher::init(const std::string& host_name) {
    // Set up serial console
    Serial.begin(115200);

    Serial.println();

    getInstanceImpl(host_name);
    LOGS(TRACE, "MNTR", "Initializing CMDPPublisher");
}

bool CMDPPublisher::begin() {
    return CMDPPublisher::getInstance().ZMTPSocket::begin();
}

bool CMDPPublisher::update() {
    CMDPPublisher::getInstance().handle_connect();
    CMDPPublisher::getInstance().handle_disconnect();
    CMDPPublisher::getInstance().handle_messages();
    return true;
}

uint16_t CMDPPublisher::getPort() {
    return CMDPPublisher::getInstance().ZMTPSocket::getPort();
}

void CMDPPublisher::handle_connect() {
    // Accept new clients as soon as they have sent their greeting
    auto new_client = query_clients();
    if(new_client) {
        for(byte i = 0; i < 8; i++) {
            if(!clients_[i]) {
                // Make sure we clear old subscriptions:
                subscriptions_[i].clear();
                update_logging_level();

                LOGS(DEBUG, "LINK", "Accepted new connection from client " + new_client.getName());

                clients_[i] = new_client;
                break;
            }
        }
    }
}

void CMDPPublisher::handle_disconnect() {
    // Stop any clients which disconnect
    for(byte i = 0; i < 8; i++) {
        if(clients_[i].disconnected()) {
            LOGS(INFO, "LINK", "Disconnecting from client " + clients_[i].getName());

            clients_[i].stop();
            subscriptions_[i].clear();
            clients_[i] = ZMTPClient();
            update_logging_level();
        }
    }
}

void CMDPPublisher::handle_messages() {
    // Work with any client that wants something
    for(byte i = 0; i < 8; i++) {
        if(clients_[i].connected() && clients_[i].available()) {
            // Read subscription message - beware, this does not have the COMMAND flag set in the message!
            ZMTPFrame msg;
            msg.recv(&clients_[i]);
            LOG(TRACE, "LINK", "Received frame with flags " + std::to_string(msg.flags));
            print_msg(&msg);

            // Decode message - %d1 is subscribe, %d0 is unsubscribe
            if(msg.size >= 1 && msg.data[0] == 1) {
                std::string topic;
                topic.assign(msg.data + 1, msg.size - 1);
                subscriptions_[i].insert(topic);
                update_logging_level();

                LOG(DEBUG, "MNTR", "Client " + std::to_string(i) + " subscribed to topic: " + topic);
                if(topic == "LOG?") {
                    LOG(TRACE, "MNTR", "Sending log notification to client " + std::to_string(i));
                    send_log_notification(&clients_[i]);
                }
            } else if(msg.size >= 1 && msg.data[0] == 0) {
                std::string topic;
                topic.assign(msg.data + 1, msg.size - 1);

                auto it = subscriptions_[i].find(topic);
                if(it != subscriptions_[i].end()) {
                    subscriptions_[i].erase(it);
                }
                update_logging_level();

                LOG(DEBUG, "MNTR", "Client " + std::to_string(i) + " unsubscribed from topic: " + topic);
            } else {
                LOG(WARNING,
                    "LINK",
                    "Unknown message with size " + std::to_string(msg.size) + " and flags " + std::to_string(msg.flags));
            }
        }
    }
}

void CMDPPublisher::update_logging_level() {

    // Loop over all logging levels, starting from low. By starting with the lowest level, we also cover situations where
    // peers have only subscribed to the prefix but not to any topic
    for(int i = 0; i < 6; i++) {
        auto lvl = (Level)i;
        auto topic = "LOG/" + get_level_identifier(lvl);

        // Loop over all subscriptions and see if we have a match for this level:
        for(byte i = 0; i < 8; i++) {
            auto pos = std::find_if(subscriptions_[i].begin(), subscriptions_[i].end(), [topic](auto const& s) {
                return (s.rfind(topic, 0) == 0);
            });
            if(pos != subscriptions_[i].end()) {
                LOG(TRACE, "MNTR", "Setting lowest subscription level to " + get_level_identifier(lvl));
                lowest_subscription_level_ = lvl;
                return;
            }
        }
    }

    LOG(TRACE, "MNTR", "Switching off logging");
    lowest_subscription_level_ = Level::OFF;
}

void CMDPPublisher::send_log_notification(ZMTPClient* client) {

    std::string topic = "LOG?";
    ZMTPFrame msg_topic {'\x1', topic.size(), topic.c_str()};

    // Second frame: header, msgpack
    MsgPack::object::timespec timestamp {now(), static_cast<uint32_t>(millis() % 1000) * 1000000};

    // serialize to msgpack
    MsgPack::Packer header_packer;
    header_packer.serialize(
        CMDP_IDENTIFIER, host_name_.c_str(), timestamp, MsgPack::map_t<MsgPack::str_t, MsgPack::str_t> {});
    ZMTPFrame msg_header {'\x1', header_packer.size(), (const char*)header_packer.data()};

    // Third frame: payload
    MsgPack::Packer payload_packer;
    payload_packer.serialize(MsgPack::map_t<MsgPack::str_t, MsgPack::str_t> {
        {"MICROSAT", ""},
        {"LINK",     ""},
        {"CTRL",     ""},
        {"MNTR",     ""},
        {"FSM",      ""}
    });
    ZMTPFrame msg_payload {0, payload_packer.size(), (const char*)payload_packer.data()};

    // Send multimessage to this peer:
    msg_topic.send(client);
    msg_header.send(client);
    msg_payload.send(client);
}

void CMDPPublisher::log(const Level level,
                        const std::string& file,
                        const __FlashStringHelper* function,
                        uint32_t line,
                        const std::string& logmsg) {
    log(level, file, function, line, {}, logmsg);
}

void CMDPPublisher::log(const Level level,
                        const std::string& file,
                        const __FlashStringHelper* function,
                        uint32_t line,
                        const std::string& name,
                        const std::string& logmsg) {

    // Log the message also to the local serial interface:
    if(level >= Level::LOG_LEVEL_SERIAL) {
        log_serial(level, file, function, line, name, logmsg);
    }

    // check if we are above the minimum logging level:
    if(level < lowest_subscription_level_) {
        return;
    }

    // First frame: topic
    std::string topic;
    topic.reserve(4 + 8 + name.size() + 1);
    topic += "LOG/";
    topic += get_level_identifier(level);
    topic += "/";
    if(!name.empty()) {
        topic += name;
    } else {
        topic += "MICROSAT";
    }
    ZMTPFrame msg_topic {'\x1', topic.size(), topic.c_str()};

    // Second frame: header, msgpack
    MsgPack::object::timespec timestamp {now(), static_cast<uint32_t>(millis() % 1000) * 1000000};

    // serialize to msgpack
    MsgPack::Packer header_packer;
    if(level != Level::TRACE) {
        header_packer.serialize(
            CMDP_IDENTIFIER, host_name_.c_str(), timestamp, MsgPack::map_t<MsgPack::str_t, MsgPack::str_t> {});
    } else {
        // Add source location for TRACE
        // clang-format off
        struct payload_t {
            MsgPack::str_t key_file {"filename"}; MsgPack::str_t file;
            MsgPack::str_t key_func {"funcname"}; MsgPack::str_t func;
            MsgPack::str_t key_line {"lineno"}; int64_t line;
            MSGPACK_DEFINE_MAP(key_file, file, key_func, func, key_line, line);
        };

        payload_t payload{
            .file = MsgPack::str_t(file.c_str()),
            .func = MsgPack::str_t(function),
            .line = static_cast<int64_t>(line)
        };
        // clang-format on
        header_packer.serialize(CMDP_IDENTIFIER, host_name_.c_str(), timestamp, payload);
    }
    ZMTPFrame msg_header {'\x1', header_packer.size(), (const char*)header_packer.data()};

    // Third frame: message
    ZMTPFrame msg_payload {0, logmsg.size(), logmsg.c_str()};

    for(byte i = 0; i < 8; i++) {
        // Skip if we have no client:
        if(!clients_[i].active() || !clients_[i].connected()) {
            continue;
        }

        // Skip if the client does not have a matching subscription:
        auto pos = std::find_if(
            subscriptions_[i].begin(), subscriptions_[i].end(), [topic](auto const& s) { return (topic.rfind(s, 0) == 0); });
        if(pos == subscriptions_[i].end()) {
            continue;
        }

        // Send multimessage to this peer:
        msg_topic.send(&clients_[i]);
        msg_header.send(&clients_[i]);
        msg_payload.send(&clients_[i]);
    }
}

void CMDPPublisher::log_serial(const Level level,
                               const std::string& file,
                               const __FlashStringHelper* function,
                               uint32_t line,
                               const std::string& logmsg) {
    log_serial(level, file, function, line, {}, logmsg);
}

void CMDPPublisher::log_serial(const Level level,
                               const std::string& file,
                               const __FlashStringHelper* function,
                               uint32_t line,
                               const std::string& name,
                               const std::string& logmsg) {

    auto t = now();
    char buff[36];
    sprintf(buff,
            "|%04d-%02d-%02d %02d:%02d:%02d.%03d| %8s ",
            year(t),
            month(t),
            day(t),
            hour(t),
            minute(t),
            second(t),
            static_cast<uint32_t>(millis() % 1000),
            get_level_identifier(level).c_str());
    Serial.print(buff);

    Serial.print("[");
    if(!name.empty()) {
        Serial.print(name.c_str());
    } else {
        Serial.print("MICROSAT");
    }
    Serial.print("] ");
    Serial.println(logmsg.c_str());
}

std::string CMDPPublisher::get_level_identifier(const CMDPPublisher::Level lvl) {

    switch(lvl) {
    case Level::TRACE: return "TRACE";
    case Level::DEBUG: return "DEBUG";
    case Level::INFO: return "INFO";
    case Level::WARNING: return "WARNING";
    case Level::STATUS: return "STATUS";
    case Level::CRITICAL: return "CRITICAL";
    default: return "OFF";
    }
}
