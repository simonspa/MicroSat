#include <utility>

#include "CHPBeater.h"

#define DEBUGLOG_DEFAULT_LOG_LEVEL_TRACE
#include <DebugLog.h>
#include <MsgPack.h>

CHPBeater::CHPBeater(const std::string& host_name, NTPClient* ntp_client)
    : ZMTPSocket(Type::SUB, Type::PUB), host_name_(host_name), time_client_(ntp_client) {}

bool CHPBeater::update() {
    // Handshaking with new clients
    handle_connect();
    handle_disconnect();
    handle_messages();

    // Check if we need to send a heartbeat just now - send one every half period to be safe:
    if((millis() - last_heartbeat_sent_) < heartbeat_period_ / 2) {
        return false;
    }
    // FIXME handle millis() rollover!

    // Send the heartbeat
    send_heartbeat();
    return true;
}

void CHPBeater::send_extrasystole(uint8_t state_code) {
    current_state_code_ = state_code;
    send_heartbeat();
}

void CHPBeater::handle_connect() {
    // Accept new clients as soon as they have sent their greeting
    auto new_client = query_clients();
    if(new_client) {
        for(byte i = 0; i < 16; i++) {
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

void CHPBeater::handle_disconnect() {
    // Stop any clients which disconnect
    // Unfortunately they seem to just vanish without requiring an explicit stopping. So we need another means to detect if
    // need to trigger log level recalculation - a boolean flag clients_active_
    for(byte i = 0; i < 16; i++) {
        if(clients_active_[i] && !clients_[i].connected()) {
            LOG_INFO("Disconnecting from client", i);

            clients_[i].stop();
            clients_active_[i] = false;
            clients_[i] = ZClient();
        }
    }
}

void CHPBeater::handle_messages() {

    for(byte i = 0; i < 16; i++) {
        if(clients_[i] && clients_[i].connected() && clients_[i].available()) {

            // Read frame:
            zmtp_msg_t msg = {0};
            zmtp_recv(&clients_[i], &msg);
            LOG_TRACE("Received frame with flags", msg.flags);
            print_msg(&msg);

            // Decode message - %d1 is subscribe, %d0 is unsubscribe
            if(msg.size == 1 && msg.data[0] == 1) {
                LOG_INFO("Client", i, "subscribed to heartbeats");
            }
        }
    }
}

void CHPBeater::send_heartbeat() {

    // Update our last sent timestamp - rather now than later...
    last_heartbeat_sent_ = millis();

    // First frame: empty delimiter
    zmtp_msg_t empty {0};
    empty.flags = '\x1'; // SNDMORE

    // Second frame: heartbeat
    zmtp_msg_t msg_heartbeat {0};
    MsgPack::object::timespec timestamp;
    if(time_client_) {
        timestamp = {time_client_->getEpochTime(), 0};
    } else {
        int64_t ts = millis();
        timestamp = {ts / 1000, static_cast<uint32_t>(ts % 1000) * 1000000};
    }

    // serialize to msgpack
    MsgPack::Packer heartbeat_packer;
    heartbeat_packer.serialize(CHP_IDENTIFIER, host_name_.c_str(), timestamp, current_state_code_, heartbeat_period_);
    memcpy(msg_heartbeat.data, heartbeat_packer.data(), heartbeat_packer.size());
    msg_heartbeat.size = heartbeat_packer.size();
    msg_heartbeat.flags = '\x1'; // SNDMORE

    for(byte i = 0; i < 16; i++) {
        // Skip if we have no client:
        if(!clients_[i] || !clients_[i].connected()) {
            continue;
        }

        // Send multimessage to this peer:
        zmtp_send(&clients_[i], &empty);
        zmtp_send(&clients_[i], &msg_heartbeat);

        LOG_DEBUG("Sent heartbeat with state",
                  (int)current_state_code_,
                  "period",
                  heartbeat_period_,
                  "to client at",
                  clients_[i].remoteIP(),
                  ":",
                  clients_[i].remotePort());
    }
}
