/**
 * @file
 * @brief MicroSat CHP Receiver
 *
 * @copyright Copyright (c) 2024-2026 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#pragma once

#include "CHPBeater.h"

#include "chirp/CHIRPManager.h"
#include "zmtp/AsyncZMTPClientPool.h"

#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

/**
 * @brief Heartbeat monitor over a pool of ZMTP SUB connections.
 *
 * Interprets each incoming message as a msgpack-serialised heartbeat,
 * tracks per-client liveness, and fires a safety callback on ERROR/SAFE
 * states or when a client runs out of lives.
 *
 * update() must be called periodically (e.g. once per main loop iteration)
 * to perform the heartbeat timeout checks.
 */
class CHPStethoscope : public AsyncZMTPClientPool<ZMTPSocketType::SUB, ZMTPSocketType::PUB> {

    /* Heartbeat remote to be tracked */
    struct Remote {
        uint8_t flags {};
        uint16_t heartbeat_period {};
        unsigned long last_heartbeat {};
        uint8_t last_state {};
        uint8_t lives {};
        IPAddress addr;
        uint16_t port {};
    };

public:
    /**
     * @brief COnstructor
     * @param callback Callback for the interrupt signal
     */
    explicit CHPStethoscope(std::function<void(const std::string&)> callback);

    /**
     * Check all tracked clients for missed heartbeats and act on flags.
     * Call this once per main-loop iteration.
     */
    bool update();

    /** Snapshot of all currently tracked remotes. */
    std::vector<const Remote*> getRemotes() const;

private:
    /* Hooks for handling connection, disconnection and messages from base pool */
    void onConnected(IPAddress addr, uint16_t port) override;
    void onMessageReceived(IPAddress addr, uint16_t port, const std::vector<ZMTPFrame>& frames) override;
    void onDeparted(IPAddress addr, uint16_t port) override;

    /* Key for remote clients, consisting of address and port */
    using Key = std::pair<uint32_t, uint16_t>;
    static Key make_key(IPAddress addr, uint16_t port);
    Remote* find_remote(IPAddress addr, uint16_t port);

    /* Map of remote clients to be tracked */
    std::map<Key, Remote> remotes_;

    /* Interrupt callback */
    std::function<void(const std::string&)> callback_;
};
