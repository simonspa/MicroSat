#include <utility>

#include "CMDPPublisher.h"

#define DEBUGLOG_DEFAULT_LOG_LEVEL_TRACE
#include <DebugLog.h>
#include <MsgPack.h>

CMDPPublisher::CMDPPublisher(const std::string& host_name, NTPClient* ntp_client)
    : ZMTPSocket(Type::SUB, Type::PUB), host_name_(host_name), time_client_(ntp_client) {}

CMDPPublisher& CMDPPublisher::getInstanceImpl(const std::string& host_name, NTPClient* ntp_client) {
    static CMDPPublisher instance {host_name, ntp_client};
    ASSERT(!instance.host_name_.empty());
    return instance;
}

void CMDPPublisher::init(const std::string& host_name, NTPClient* ntp_client) {
    LOG_TRACE("Initializing CMDPPublisher");
    getInstanceImpl(host_name, ntp_client);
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

                LOG_INFO(
                    "Accepted new connection from client", i, "at", new_client.remoteIP(), ":", new_client.remotePort());

                clients_[i] = new_client;
                clients_active_[i] = true;
                break;
            }
        }
    }
}

void CMDPPublisher::handle_disconnect() {
    // Stop any clients which disconnect
    // Unfortunately they seem to just vanish without requiring an explicit stopping. So we need another means to detect if
    // need to trigger log level recalculation - a boolean flag clients_active_
    for(byte i = 0; i < 8; i++) {
        if(clients_active_[i] && !clients_[i].connected()) {
            LOG_INFO("Disconnecting from client", i);

            clients_[i].stop();
            clients_active_[i] = false;
            subscriptions_[i].clear();
            clients_[i] = ZClient();
            update_logging_level();
        }
    }
}

void CMDPPublisher::handle_messages() {
    // Work with any client that wants something
    for(byte i = 0; i < 8; i++) {
        if(clients_[i] && clients_[i].connected() && clients_[i].available()) {
            // Read subscription message - beware, this does not have the COMMAND flag set in the message!
            zmtp_msg_t msg = {0};
            zmtp_recv(&clients_[i], &msg);
            LOG_TRACE("Received frame with flags", msg.flags);
            print_msg(&msg);

            // Decode message - %d1 is subscribe, %d0 is unsubscribe
            if(msg.size >= 1 && msg.data[0] == 1) {
                std::string topic;
                topic.assign(msg.data + 1, msg.size - 1);
                subscriptions_[i].insert(topic);
                update_logging_level();

                LOG_INFO("Client", i, "subscribed to topic: ", topic.c_str());
            } else if(msg.size >= 1 && msg.data[0] == 0) {
                std::string topic;
                topic.assign(msg.data + 1, msg.size - 1);

                auto it = subscriptions_[i].find(topic);
                if(it != subscriptions_[i].end()) {
                    subscriptions_[i].erase(it);
                }
                update_logging_level();

                LOG_INFO("Client", i, "unsubscribed from topic: ", topic.c_str());
            } else {
                LOG_WARN("Unknown message with size ", msg.size, "and flags", msg.flags);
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
                return (topic.rfind(s, 0) == 0);
            });
            if(pos != subscriptions_[i].end()) {
                LOG_TRACE("Setting lowest subscription level to", get_level_identifier(lvl).c_str());
                lowest_subscription_level_ = lvl;
                return;
            }
        }
    }

    LOG_TRACE("Switching off logging");
    lowest_subscription_level_ = Level::OFF;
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

    // check if we are above the minimum logging level:
    if(level < lowest_subscription_level_) {
        LOG_TRACE("Not logging, message level",
                  get_level_identifier(level).c_str(),
                  "below lowest level",
                  get_level_identifier(lowest_subscription_level_).c_str());
        return;
    }

    // First frame: topic
    std::string topic;
    topic.reserve(4 + 8 + name.size() + 1);
    topic += "LOG/";
    topic += get_level_identifier(level);
    if(!name.empty()) {
        topic += "/";
        topic += name;
    }

    zmtp_msg_t msg_topic {0};
    strcpy(msg_topic.data, topic.c_str());
    msg_topic.size = topic.size();
    msg_topic.flags = '\x1'; // SNDMORE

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
    memcpy(msg_header.data, header_packer.data(), header_packer.size());
    msg_header.size = header_packer.size();
    msg_header.flags = '\x1'; // SNDMORE

    // Third frame: message
    zmtp_msg_t msg_payload {0};
    strcpy(msg_payload.data, logmsg.c_str());
    msg_payload.size = logmsg.size();
    LOG_TRACE("Prepared:", msg_payload.data);

    for(byte i = 0; i < 8; i++) {
        // Skip if we have no client:
        if(!clients_[i] || !clients_[i].connected()) {
            continue;
        }

        // Skip if the client does not have a matching subscription:
        auto pos = std::find_if(
            subscriptions_[i].begin(), subscriptions_[i].end(), [topic](auto const& s) { return (topic.rfind(s, 0) == 0); });
        if(pos == subscriptions_[i].end()) {
            continue;
        }

        // Send multimessage to this peer:
        zmtp_send(&clients_[i], &msg_topic);
        zmtp_send(&clients_[i], &msg_header);
        zmtp_send(&clients_[i], &msg_payload);

        LOG_TRACE("   ...published to client", i);
    }
}

std::string CMDPPublisher::get_level_identifier(CMDPPublisher::Level lvl) {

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
