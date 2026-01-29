/**
 * @file
 * @brief MicroSat CMDP Publisher implementation
 *
 * @copyright Copyright (c) 2024-2026 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#include "CMDPPublisher.h"

#include <Arduino.h>
#include <MsgPack.h>
#include <TimeLib.h>

#include "ZMTPFrame.h"

CMDPPublisher::CMDPPublisher(const std::string& host_name)
    : AsyncZMTPServer<ZMTPSocketType::PUB, ZMTPSocketType::SUB>(), host_name_(host_name) {}

CMDPPublisher& CMDPPublisher::getInstanceImpl(const std::string& host_name) {
    static CMDPPublisher instance {host_name};
    assert(!instance.host_name_.empty());
    return instance;
}

void CMDPPublisher::init(const std::string& host_name) {
    // Set up serial console
    Serial.begin(115200);

    Serial.println();

    getInstanceImpl(host_name);
    LOGS(TRACE, "LINK", "Initializing CMDPPublisher");
}

bool CMDPPublisher::begin() {
    return CMDPPublisher::getInstance().AsyncZMTPServer<ZMTPSocketType::PUB, ZMTPSocketType::SUB>::begin();
}

uint16_t CMDPPublisher::getPort() {
    return CMDPPublisher::getInstance().AsyncZMTPServer<ZMTPSocketType::PUB, ZMTPSocketType::SUB>::getPort();
}

void CMDPPublisher::onFrameReceived(CMDPClient* client, ZMTPFrame* frame) {

    if(!frame || frame->size < 1) {
        delete frame;
        return;
    }

    // First byte is subscription flag: 0x01 = subscribe, 0x00 = unsubscribe
    bool subscribe = (frame->data[0] == 0x01);

    // Rest is topic
    std::string topic;
    if(frame->size > 1) {
        topic = std::string(frame->data + 1, frame->size - 1);
    }

    handle_subscription(client, subscribe, topic);

    delete frame;
}

void CMDPPublisher::onClientDisconnected(CMDPClient* client) {

    LOG(TRACE, "LINK", "Clearing subscription topics");

    // Remove all subscriptions for this client
    subscriptions_.erase(std::remove_if(subscriptions_.begin(),
                                        subscriptions_.end(),
                                        [client](const Subscription& sub) { return sub.client == client; }),
                         subscriptions_.end());

    // Update logging level:
    update_logging_level();

    // Call base class implementation
    AsyncZMTPServer<ZMTPSocketType::PUB, ZMTPSocketType::SUB>::onClientDisconnected(client);
}

bool CMDPPublisher::topic_matches(const std::string& topic, const std::string& subscription_prefix) const {
    // Empty subscription means subscribe to everything
    if(subscription_prefix.empty()) {
        return true;
    }

    // Check if topic starts with subscription prefix
    if(topic.size() < subscription_prefix.size()) {
        return false;
    }

    return topic.compare(0, subscription_prefix.size(), subscription_prefix) == 0;
}

void CMDPPublisher::handle_subscription(CMDPClient* client, bool subscribe, const std::string& topic) {

    if(subscribe) {
        // Add subscription
        Subscription sub;
        sub.prefix = topic;
        sub.client = client;
        subscriptions_.push_back(sub);

        if(topic.empty()) {
            LOG(TRACE, "MNTR", "Client " + client->getEndpoint() + " subscribed to ALL topics");
        } else if(topic == "LOG?") {
            LOG(TRACE, "MNTR", "Client " + client->getEndpoint() + " subscribed log notifications");
            send_log_notification(client);
        } else {
            LOG(TRACE, "MNTR", "Client " + client->getEndpoint() + " subscribed to topic: " + topic);
        }

    } else {
        // Remove subscription
        subscriptions_.erase(std::remove_if(subscriptions_.begin(),
                                            subscriptions_.end(),
                                            [client, &topic](const Subscription& sub) {
                                                return sub.client == client && sub.prefix == topic;
                                            }),
                             subscriptions_.end());

        LOG(TRACE, "MNTR", "Client " + std::string(client->getEndpoint().c_str()) + " unsubscribed from topic: " + topic);
    }

    // Update logging level:
    update_logging_level();
}

void CMDPPublisher::update_logging_level() {
    LOG(TRACE, "LINK", "Updating log level...");

    // Loop over all logging levels, starting from low. By starting with the lowest level, we also cover situations where
    // peers have only subscribed to the prefix but not to any topic
    for(int i = 0; i < 6; i++) {
        auto lvl = (Log::Level)i;
        auto topic = "LOG/" + Log::getLevelIdentifier(lvl);

        // Loop over all subscriptions and see if we have a match for this level:
        auto pos = std::find_if(subscriptions_.begin(), subscriptions_.end(), [topic](auto const& s) {
            return (topic.rfind(s.prefix, 0) == 0);
        });
        if(pos != subscriptions_.end()) {
            LOG(TRACE, "MNTR", "Setting lowest subscription level to " + Log::getLevelIdentifier(lvl));
            lowest_subscription_level_ = lvl;
            return;
        }
    }

    LOG(TRACE, "MNTR", "Switching off logging");
    lowest_subscription_level_ = Log::Level::OFF;
}

void CMDPPublisher::send_log_notification(CMDPClient* client) {

    std::string topic = "LOG?";
    std::vector<ZMTPFrame> message;
    message.emplace_back(ZMTP_FLAG_MORE, topic.c_str(), topic.size());

    // Second frame: header, msgpack
    MsgPack::object::timespec timestamp {now(), static_cast<uint32_t>(millis() % 1000) * 1000000};

    // serialize to msgpack
    MsgPack::Packer header_packer;
    header_packer.serialize(
        CMDP_IDENTIFIER, host_name_.c_str(), timestamp, MsgPack::map_t<MsgPack::str_t, MsgPack::str_t> {});
    message.emplace_back(ZMTP_FLAG_MORE, (const char*)header_packer.data(), header_packer.size());

    // Third frame: payload
    MsgPack::Packer payload_packer;
    payload_packer.serialize(MsgPack::map_t<MsgPack::str_t, MsgPack::str_t> {
        {"MICROSAT", ""},
        {"LINK",     ""},
        {"CTRL",     ""},
        {"MNTR",     ""},
        {"FSM",      ""}
    });
    message.emplace_back(0, (const char*)payload_packer.data(), payload_packer.size());

    // Send multi-frame message to this peer:
    sendMessage(client, message);
}

void CMDPPublisher::log(const Log::Level level,
                        const std::string& file,
                        const __FlashStringHelper* function,
                        uint32_t line,
                        const std::string& name,
                        const std::string& logmsg) {
    // Log the message also to the local serial interface:
    if(level >= Log::Level::LOG_LEVEL_SERIAL) {
        log_serial(level, file, function, line, name, logmsg);
    }

    // Do not log debug & trace via CMDP
    // if(level <= Log::Level::TRACE) {
    // return;
    // }

    // check if we are above the minimum logging level:
    if(level < lowest_subscription_level_) {
        Serial.println("NOPE: subscription level");
        return;
    }

    // Build topic
    std::string topic;
    topic.reserve(4 + 8 + (name.empty() ? 8 : name.size()) + 1);
    topic += "LOG/";
    topic += Log::getLevelIdentifier(level);
    topic += "/";
    topic += (name.empty() ? "MICROSAT" : name);

    // Find all clients with matching subscriptions
    std::vector<CMDPClient*> matched_clients;

    for(const auto& sub : subscriptions_) {
        if(topic_matches(topic, sub.prefix)) {
            // Avoid duplicates (same client might have multiple matching prefixes)
            if(std::find(matched_clients.begin(), matched_clients.end(), sub.client) == matched_clients.end()) {
                matched_clients.push_back(sub.client);
            }
        }
    }

    if(matched_clients.empty()) {
        Serial.println("NOPE: no clients");
        return;
    }

    std::vector<ZMTPFrame> message;
    message.emplace_back(ZMTP_FLAG_MORE, topic.c_str(), topic.size());

    // Second frame: header, msgpack
    MsgPack::object::timespec timestamp {now(), static_cast<uint32_t>(millis() % 1000) * 1000000};

    // serialize to msgpack
    MsgPack::Packer header_packer;
    if(level != Log::Level::TRACE) {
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

    message.emplace_back(ZMTP_FLAG_MORE, (const char*)header_packer.data(), header_packer.size());
    message.emplace_back(0, logmsg.c_str(), logmsg.size());

    // Send topic frame + message frames to all matched subscribers
    for(auto* client : matched_clients) {
        if(!client->isConnected()) {
            Serial.println("NOPE: not connected");
            continue;
        }

        // Send message frames
        Serial.println("YOPE: out");
        sendMessage(client, message);
    }
}

void CMDPPublisher::log_serial(const Log::Level level,
                               const std::string& file,
                               const __FlashStringHelper* function,
                               uint32_t line,
                               const std::string& name,
                               const std::string& logmsg) {

    if(level < Log::Level::LOG_LEVEL_SERIAL) {
        return;
    }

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
            Log::getLevelIdentifier(level).c_str());
    Serial.print(buff);

    Serial.print("[");
    if(!name.empty()) {
        Serial.print(name.c_str());
    } else {
        Serial.print("DEFAULT");
    }
    Serial.print("] ");
    Serial.println(logmsg.c_str());
}
