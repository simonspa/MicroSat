#include <utility>

#include "CMDPPublisher.h"

#define DEBUGLOG_DEFAULT_LOG_LEVEL_TRACE
#include <DebugLog.h>
#include <MsgPack.h>

CMDPPublisher::CMDPPublisher(const std::string& host_name, uint16_t port, NTPClient* ntp_client) : host_name_(host_name), publisher_(port), time_client_(ntp_client) {}

CMDPPublisher& CMDPPublisher::getInstanceImpl(const std::string& host_name, uint16_t port, NTPClient* ntp_client) {
    static CMDPPublisher instance{ host_name, port, ntp_client };
    ASSERT(!instance.host_name_.empty());
    return instance;
}

void CMDPPublisher::init(const std::string& host_name, uint16_t port, NTPClient* ntp_client) {
    LOG_TRACE("Initializing CMDPPublisher");
    getInstanceImpl(host_name, port, ntp_client);
}

bool CMDPPublisher::begin() {
    CMDPPublisher::getInstance().publisher_.begin();
    return true;
}

bool CMDPPublisher::update() {
    CMDPPublisher::getInstance().handle_connect();
    CMDPPublisher::getInstance().handle_disconnect();
    CMDPPublisher::getInstance().handle_messages();
    return true;
}

void CMDPPublisher::handle_connect() {
    // Accept new clients as soon as they have sent their greeting
    WiFiClient new_client = publisher_.accept();
    if(new_client) {
        for(byte i = 0; i < 8; i++) {
            if(!clients_[i]) {
                // Make sure we clear old subscriptions:
                subscriptions_[i].clear();
                update_logging_level();

                LOG_INFO("Received connection from client", i, "at", new_client.remoteIP(), ":", new_client.remotePort());

                // Send greeting (64 octets)
                static zmtp_greeting_t outgoing = {
                    { 0xFF, 0, 0, 0, 0, 0, 0, 0, 1, 0x7F },
                    { 3, 0 },
                    { 'N', 'U', 'L', 'L', 0 },
                    { 0 },
                    { 0 }
                };

                zmtp_greeting_t incoming;

                // Send our signature and read peer signature
                new_client.write(outgoing.signature, sizeof(outgoing.signature));
                int iBytes = new_client.readBytes(incoming.signature, sizeof(incoming.signature));
                if(iBytes != sizeof(outgoing.signature) || memcmp(outgoing.signature, incoming.signature, 10)) {
                    LOG_ERROR("Incompatible ZMTP signature");
                    break;
                }
                LOG_DEBUG("Verified ZMTP signature match");

                // Send and read versions - only compare major version
                new_client.write(outgoing.version, sizeof(outgoing.version));
                iBytes = new_client.readBytes(incoming.version, sizeof(incoming.version));
                if(iBytes != sizeof(outgoing.version) || outgoing.version[0] != incoming.version[0]) {
                    LOG_ERROR("Incompatible ZMTP version received:", incoming.version[0]);
                    break;
                }
                LOG_DEBUG("Verified ZMTP version match");

                // Send and receive the remainder of the greeting
                new_client.write(outgoing.mechanism, sizeof(outgoing.mechanism));
                new_client.write(outgoing.as_server, sizeof(outgoing.as_server));
                new_client.write(outgoing.filler, sizeof(outgoing.filler));
                new_client.readBytes(incoming.mechanism, sizeof(incoming.mechanism));
                new_client.readBytes(incoming.as_server, sizeof(incoming.as_server));
                new_client.readBytes(incoming.filler, sizeof(incoming.filler));

                // Do NULL security handshake (0x4 for command, size 25)
                zmtp_msg_t handshake = {
                    .flags = 0x4,
                    .size = 25
                };
                // Message content:
                // command size (5) and command ("READY")
                // property size (11) and property ("Socket-Type")
                // filler (3x 0), value size (3) and value ("PUB")
                memcpy(handshake.data, "\x05\x52\x45\x41\x44\x59\x0B\x53\x6F\x63\x6B\x65\x74\x2D\x54\x79\x70\x65\x00\x00\x00\x03\x50\x55\x42", 25);
                zmtp_send(&new_client, &handshake);

                // Read handshake from subscriber
                zmtp_recv(&new_client, &handshake);
                print_msg(&handshake);
                if(handshake.size == 25 && handshake.data[22] == 'S' && handshake.data[23] == 'U' && handshake.data[24] == 'B') {
                    LOG_DEBUG("Verified that remote peer is SUB socket, accepting.");
                    clients_[i] = new_client;
                    clients_active_[i] = true;
                }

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
        if (clients_active_[i] && !clients_[i].connected()) {
            LOG_INFO("Disconnecting from client", i);

            clients_[i].stop();
            clients_active_[i] = false;
            subscriptions_[i].clear();
            clients_[i] = WiFiClient();
            update_logging_level();
        }
    }
}

void CMDPPublisher::handle_messages() {
    // Work with any client that wants something
    for(byte i = 0; i < 8; i++) {
        if (clients_[i] && clients_[i].connected() && clients_[i].available()) {
            // Read message
            zmtp_msg_t msg = { 0 };
            zmtp_recv (&clients_[i], &msg);
            print_msg(&msg);

            // Do something with the messages:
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
                LOG_WARN("Unknown message with size ", msg.size, "and flags", msg.data[0]);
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
            auto pos = std::find_if(subscriptions_[i].begin(), subscriptions_[i].end(), [topic](auto const &s) {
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
        LOG_TRACE("Not logging, message level", get_level_identifier(level).c_str(), "below lowest level", get_level_identifier(lowest_subscription_level_).c_str());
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

    zmtp_msg_t msg_topic { 0 };
    strcpy(msg_topic.data, topic.c_str());
    msg_topic.size = topic.size();
    msg_topic.flags = '\x1'; // SNDMORE

    // Second frame: header, msgpack
    zmtp_msg_t msg_header { 0 };
    MsgPack::object::timespec timestamp;
    if(time_client_) {
        timestamp = {time_client_->getEpochTime(), 0};
    } else {
        int64_t ts = millis();
        timestamp = {ts / 1000, static_cast<uint32_t>(ts % 1000) * 1000000};
    }
    // Empty set of tags
    MsgPack::map_t<MsgPack::str_t, MsgPack::str_t> tags{};

    // serialize to msgpack
    MsgPack::Packer header_packer;
    header_packer.serialize(CMDP_IDENTIFIER, host_name_.c_str(), timestamp, tags);
    memcpy(msg_header.data, header_packer.data(), header_packer.size());
    msg_header.size = header_packer.size();
    msg_header.flags = '\x1'; // SNDMORE

    // Third frame: message
    zmtp_msg_t msg_payload { 0 };
    MsgPack::Packer payload_packer;

    if(level != Level::TRACE) {
        MsgPack::map_t<MsgPack::str_t, MsgPack::str_t> payload{{"msg", MsgPack::str_t(logmsg.c_str())}};
        payload_packer.serialize(payload);
    } else {
        // Add source location for TRACE
        struct payload_t {
            MsgPack::str_t key_msg {"msg"}; MsgPack::str_t msg;
            MsgPack::str_t key_file {"filename"}; MsgPack::str_t file;
            MsgPack::str_t key_func {"funcname"}; MsgPack::str_t func;
            MsgPack::str_t key_line {"lineno"}; int64_t line;
            MSGPACK_DEFINE_MAP(key_msg, msg, key_file, file, key_func, func, key_line, line);
        };

        payload_t payload{
            .msg = MsgPack::str_t(logmsg.c_str()),
            .file = MsgPack::str_t(file.c_str()),
            .func = MsgPack::str_t(function),
            .line = static_cast<int64_t>(line)
        };
        payload_packer.serialize(payload);
    }

    memcpy(msg_payload.data, payload_packer.data(), payload_packer.size());
    msg_payload.size = payload_packer.size();
    LOG_TRACE("Prepared:", msg_payload.data);

    for(byte i = 0; i < 8; i++) {
        // Skip if we have no client:
        if (!clients_[i] || !clients_[i].connected()) {
            continue;
        }

        // Skip if the client does not have a matching subscription:
        auto pos = std::find_if(subscriptions_[i].begin(), subscriptions_[i].end(), [topic](auto const &s) { return (topic.rfind(s, 0) == 0); });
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

void CMDPPublisher::zmtp_recv(WiFiClient* client, zmtp_msg_t *msg) {
    client->readBytes((byte *)msg, 2);
    client->readBytes(msg->data, msg->size);
}

void CMDPPublisher::zmtp_send(WiFiClient* client, zmtp_msg_t *msg) {
    client->write((byte *)msg, msg->size + 2);
    client->flush();
}

void CMDPPublisher::print_bytes(int bytes, char* buf) {
    if (bytes) {
        char* line = new char[3 * bytes + 6];
        sprintf(line, "[%02d] ", bytes);
        for (int i=0;i<bytes;i++) {
            sprintf(line + i*3 + 5, "|%02X", buf[i]);
        }
        sprintf(line + bytes*3 + 5, "|");
        LOG_DEBUG(line);
    }
}

void CMDPPublisher::print_msg(zmtp_msg_t* msg) {
    print_bytes(msg->size, msg->data);
}

std::string CMDPPublisher::get_level_identifier(CMDPPublisher::Level lvl){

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
