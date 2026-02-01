/**
 * @file
 * @brief CHP heartbeat sender implementation
 *
 * @copyright Copyright (c) 2024 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#include <utility>

#include "CHPBeater.h"

#include "log.h"

#include <MsgPack.h>
#include <TimeLib.h>

CHPBeater::CHPBeater(const std::string& host_name)
    : AsyncZMTPServer<ZMTPSocketType::PUB, ZMTPSocketType::SUB>(), host_name_(host_name) {}

bool CHPBeater::update() {
    // Check if we need to send a heartbeat just now - send the next 20% earlier
    if((millis() - last_heartbeat_sent_) < (heartbeat_period_ * 8 / 10)) {
        return false;
    }
    // FIXME handle millis() rollover!

    // No clients connected, no need to send heartbeats:
    if(getClientCount() == 0) {
        return false;
    }

    // Send the heartbeat
    send_heartbeat(false);
    return true;
}

void CHPBeater::send_extrasystole(uint8_t state_code) {
    LOG(DEBUG, "LINK", "Received extrasystole request for code " + std::to_string((int)state_code));
    current_state_code_ = state_code;
    send_heartbeat(true);
}

void CHPBeater::recalculate_heartbeat_period() {
    const auto sub = std::max(getClientCount(), static_cast<size_t>(1)) - 1;
    auto new_heartbeat_period =
        std::min(max_heartbeat_period_,
                 std::max(CHP_MIN_INTERVAL * 1000,
                          static_cast<long unsigned int>(CHP_MIN_INTERVAL * 1000 * std::sqrt(sub) * CHP_LOAD_FACTOR)));

    if(new_heartbeat_period != heartbeat_period_) {
        heartbeat_period_ = new_heartbeat_period;
        LOG(DEBUG, "LINK", "Recalculated heartbeat interval to " + std::to_string(heartbeat_period_) + "ms");
    }
}

void CHPBeater::onClientDisconnected(CHPClient* client) {
    LOG(DEBUG, "LINK", "Disconnecting from client " + client->getEndpoint());

    // Recalculate heartbeat period, valid for the heartbeat after this one, but announce new period now:
    recalculate_heartbeat_period();

    // Send extrasystole to inform about the new period:
    send_heartbeat(true);
}

void CHPBeater::onClientConnected(CHPClient* client) {
    LOG(DEBUG, "LINK", "Accepted new connection from client " + client->getEndpoint());

    // Recalculate heartbeat period, valid for the heartbeat after this one, but announce new period now:
    recalculate_heartbeat_period();

    // Send extrasystole to inform about the new period:
    send_heartbeat(true);
}

void CHPBeater::onFrameReceived(CHPClient* client, ZMTPFrame* frame) {
    LOGS(TRACE, "LINK", "Received frame with flags " + std::to_string(frame->flags));
    LOG(DEBUG, "LINK", "Client " + client->getEndpoint() + " subscribed to heartbeats");
}

void CHPBeater::send_heartbeat(bool extrasystole) {

    // Update our last sent timestamp - rather now than later...
    last_heartbeat_sent_ = millis();

    MsgPack::object::timespec timestamp {now(), static_cast<uint32_t>(millis() % 1000) * 1000000};

    auto flags = (extrasystole ? MessageFlags::IS_EXTRASYSTOLE : MessageFlags::NONE);

    // serialize to msgpack
    MsgPack::Packer heartbeat_packer;
    heartbeat_packer.serialize(
        CHP_IDENTIFIER, host_name_.c_str(), timestamp, current_state_code_, static_cast<uint8_t>(flags), heartbeat_period_);
    const auto frame = ZMTPFrame(0, (const char*)heartbeat_packer.data(), heartbeat_packer.size());

    // Send to everyone
    broadcastFrame(frame);
    LOG(TRACE,
        "LINK",
        "Sent heartbeat with state " + std::to_string((int)current_state_code_) + " period " +
            std::to_string(heartbeat_period_) + " to " + std::to_string(getClientCount()) +
            " clients, time: " + std::to_string(last_heartbeat_sent_));
}
