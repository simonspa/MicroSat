/**
 * @file
 * @brief MicroSat CHP Receiver Implementation
 *
 * @copyright Copyright (c) 2024-2026 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#include "CHPStethoscope.h"

#include <MsgPack.h>
#include "log.h"

CHPStethoscope::CHPStethoscope(std::function<void(const std::string&)> callback) : callback_(std::move(callback)) {}

CHPStethoscope::Key CHPStethoscope::make_key(IPAddress addr, uint16_t port) {
    return {static_cast<uint32_t>(addr), port};
}

CHPStethoscope::Remote* CHPStethoscope::find_remote(IPAddress addr, uint16_t port) {
    auto it = remotes_.find(make_key(addr, port));
    return (it != remotes_.end()) ? &it->second : nullptr;
}

void CHPStethoscope::onConnected(IPAddress addr, uint16_t port) {
    Remote& remote = remotes_[make_key(addr, port)];
    remote.addr = addr;
    remote.port = port;
    remote.lives = 3;
    remote.heartbeat_period = CHP_MAX_INTERVAL * 1000;
    remote.flags = MessageFlags::TRIGGER_INTERRUPT;
    remote.last_heartbeat = millis();

    LOG(DEBUG, "LINK", "New remote client connected: " + std::string(addr.toString().c_str()) + ":" + std::to_string(port));
}

void CHPStethoscope::onMessageReceived(IPAddress addr, uint16_t port, const std::vector<ZMTPFrame>& frames) {
    auto* remote = find_remote(addr, port);
    if(!remote) {
        return;
    }

    if(frames.empty() || !frames[0].data || frames[0].size == 0) {
        return;
    }

    MsgPack::Unpacker unpacker;
    MsgPack::str_t identifier {};
    MsgPack::str_t host {};
    MsgPack::object::timespec timestamp {};

    unpacker.feed((uint8_t*)frames[0].data, frames[0].size);
    unpacker.deserialize(identifier, host, timestamp, remote->last_state, remote->flags, remote->heartbeat_period);

    LOGS(TRACE,
         "LINK",
         "Deserialized heartbeat from " + std::string(addr.toString().c_str()) + ":" + std::to_string(port) +
             " — state=" + std::to_string(remote->last_state) + " flags=" + std::to_string(remote->flags) +
             " period=" + std::to_string(remote->heartbeat_period));

    // Replenish lives, update last heartbeat time tag
    remote->lives = 3;
    remote->last_heartbeat = millis();

    // Check for any anomalous states
    if(remote->flags & MessageFlags::TRIGGER_INTERRUPT) {
        // ERROR or SAFE state detected — act immediately
        if(remote->last_state == 0xF0 || remote->last_state == 0xE0) {
            const std::string state_string = (remote->last_state == 0xF0) ? "ERROR" : "SAFE";
            LOG(WARNING,
                "LINK",
                "Detected " + state_string + " state on client " + std::string(remote->addr.toString().c_str()) + ":" +
                    std::to_string(remote->port));
            callback_("Detected " + state_string + " state on client " + std::string(remote->addr.toString().c_str()) + ":" +
                      std::to_string(remote->port));
        }
    }
}

void CHPStethoscope::onDeparted(IPAddress addr, uint16_t port) {
    auto* remote = find_remote(addr, port);
    if(!remote) {
        return;
    }

    // check if departure is allowed
    if(remote->flags & MessageFlags::DENY_DEPARTURE) {
        LOG(WARNING,
            "LINK",
            "Client " + std::string(addr.toString().c_str()) + ":" + std::to_string(port) +
                " departed but requested DENY_DEPARTURE");
        callback_("Client " + std::string(addr.toString().c_str()) + ":" + std::to_string(port) +
                  " departed but requested DENY_DEPARTURE");
    }

    remotes_.erase(make_key(addr, port));
}

std::vector<const CHPStethoscope::Remote*> CHPStethoscope::getRemotes() const {
    std::vector<const Remote*> out;
    out.reserve(remotes_.size());
    for(const auto& pair : remotes_) {
        out.push_back(&pair.second);
    }
    return out;
}

bool CHPStethoscope::update() {
    // Snapshot the keys so that remove_client() inside the loop does not invalidate iterator
    std::vector<Key> keys;
    keys.reserve(remotes_.size());
    for(const auto& pair : remotes_) {
        keys.push_back(pair.first);
    }

    for(const Key& key : keys) {
        auto it = remotes_.find(key);
        if(it == remotes_.end()) {
            continue;
        }

        Remote& remote = it->second;

        // Check for a missed heartbeat
        // FIXME millis rollover!
        if((millis() - remote.last_heartbeat) > remote.heartbeat_period) {
            remote.lives--;
            remote.last_heartbeat = millis();

            LOG(DEBUG,
                "LINK",
                "Missed heartbeat from " + std::string(remote.addr.toString().c_str()) + ":" + std::to_string(remote.port) +
                    ", lives=" + std::to_string(remote.lives));
        }

        // No lives left — client is gone
        if(remote.lives <= 0) {
            if(remote.flags & MessageFlags::TRIGGER_INTERRUPT) {
                LOG(DEBUG,
                    "LINK",
                    "No lives left for " + std::string(remote.addr.toString().c_str()) + ":" + std::to_string(remote.port));
                callback_("No signs of life detected anymore from " + std::string(remote.addr.toString().c_str()) + ":" +
                          std::to_string(remote.port));

                IPAddress addr = remote.addr;
                uint16_t port = remote.port;
                remotes_.erase(key);
                remove_client(addr, port);
            }
        }
    }
    return true;
}
