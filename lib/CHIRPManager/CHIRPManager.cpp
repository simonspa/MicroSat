/**
 * @file
 * @brief MicroSat Asynchronous CHIRP Manager Implementation
 *
 * @copyright Copyright (c) 2024-2026 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#include "CHIRPManager.h"
#include "log.h"

#include <algorithm>
#include <cstring>

#include <lwip/igmp.h>
#include <lwip/ip_addr.h>

static MD5Builder md5(std::string str) {
    // CHIRP MD5 identifier are built from lower-case host name
    std::transform(str.begin(), str.end(), str.begin(), ::tolower);

    MD5Builder _md5;
    _md5.begin();
    _md5.add(str.c_str());
    _md5.calculate();
    return _md5;
}

bool CHIRPManager::RegisteredService::operator<(const CHIRPManager::RegisteredService& other) const {
    // Sort first by service id
    if(identifier < other.identifier) {
        return true;
    }
    if(identifier > other.identifier) {
        return false;
    }
    // Then by port
    return port < other.port;
}

CHIRPManager::CHIRPManager(const std::string& group_name, const std::string& host_name)
    : group_id_(md5(group_name)), host_id_(md5(host_name)) {}

CHIRPManager::~CHIRPManager() {
    // Clean up
    UnregisterServices();
    udp_.close();
}

bool CHIRPManager::begin() {
    LOG(TRACE,
        "LINK",
        "Starting async multicast client on " + std::string(WiFi.localIP().toString().c_str()) + ", Multicast to " +
            std::string(CHIRP_MULTICAST_ADDR.toString().c_str()) + ":" + std::to_string(CHIRP_PORT));

    // Listen on multicast address
    if(!udp_.listenMulticast(CHIRP_MULTICAST_ADDR, CHIRP_PORT, CHIRP_TTL)) {
        LOG(CRITICAL, "LINK", "Failed to start AsyncUDP multicast listener");
        return false;
    }

    // We need to manually join the defined multicast group
    ip_addr_t multicast_addr;
    multicast_addr.addr = static_cast<uint32_t>(CHIRP_MULTICAST_ADDR);

    if(igmp_joingroup(IP_ADDR_ANY, &multicast_addr) != ERR_OK) {
        LOG(CRITICAL, "LINK", "Issue joining multicast group");
    }

    // Register packet handler (this is the async part!)
    udp_.onPacket([this](AsyncUDPPacket& packet) { this->onPacket(packet); });

    LOG(INFO, "LINK", "AsyncCHIRP manager started successfully");
    return true;
}

bool CHIRPManager::RegisterService(ServiceIdentifier service_id, uint16_t port) {
    const RegisteredService service {service_id, port};

    const auto insert_ret = registered_services_.insert(service);
    const bool actually_inserted = insert_ret.second;

    if(actually_inserted) {
        sendMessage(MessageType::OFFER, service);
        LOG(INFO, "LINK", "Registered service " + std::to_string((uint8_t)service_id) + " on port " + std::to_string(port));
    }

    return actually_inserted;
}

bool CHIRPManager::UnregisterService(ServiceIdentifier service_id, uint16_t port) {
    const RegisteredService service {service_id, port};

    const auto erase_ret = registered_services_.erase(service);
    const bool actually_erased = erase_ret > 0;

    if(actually_erased) {
        sendMessage(MessageType::DEPART, service);
        LOG(INFO,
            "LINK",
            "Unregistered service " + std::to_string((uint8_t)service_id) + " on port " + std::to_string(port));
    }

    return actually_erased;
}

void CHIRPManager::UnregisterServices() {
    for(auto service : registered_services_) {
        sendMessage(MessageType::DEPART, service);
    }
    registered_services_.clear();
}

bool CHIRPManager::RegisterCallback(ServiceIdentifier service_id, ServiceCallback callback) {
    const auto insert_ret = service_callbacks_.insert({service_id, callback});
    const bool actually_inserted = insert_ret.second;

    if(actually_inserted) {
        // Send a REQUEST beacon for this service
        const RegisteredService service {service_id, 0};
        sendMessage(MessageType::REQUEST, service);
        LOG(INFO, "LINK", "Registered callback for service " + std::to_string((uint8_t)service_id));
    }

    return actually_inserted;
}

bool CHIRPManager::UnregisterCallback(ServiceIdentifier service_id) {
    auto removed = service_callbacks_.erase(service_id);
    return removed > 0;
}

void CHIRPManager::UnregisterCallbacks() {
    service_callbacks_.clear();
}

void CHIRPManager::onPacket(AsyncUDPPacket& packet) {
    // This callback runs asynchronously when a packet arrives

    size_t packet_size = packet.length();

    LOG(TRACE, "LINK", "Received UDP packet via " + std::string(packet.localIP().toString().c_str()));

    if(packet_size != CHIRP_MESSAGE_LENGTH) {
        LOG(TRACE, "LINK", "Received UDP packet with incorrect length " + std::to_string(packet_size) + " - discarding");
        return;
    }

    LOG(TRACE,
        "LINK",
        "Received UDP packet of size " + std::to_string(packet_size) + " from " +
            std::string(packet.remoteIP().toString().c_str()));

    // Get packet data
    const uint8_t* buffer = packet.data();

    // Verify the incoming packet
    if(memcmp(buffer, CHIRP_IDENTIFIER, 6)) {
        LOG(TRACE, "LINK", "Received UDP packet with incorrect protocol identifier - discarding");
        return;
    }

    LOG(TRACE, "LINK", "Received CHIRP beacon with identifier " + std::string(CHIRP_IDENTIFIER));

    // Read message type
    auto type = MessageType(buffer[6]);

    // Compare group ID
    byte my_group[16];
    group_id_.getBytes(my_group);
    if(memcmp(buffer + 7, my_group, 16)) {
        LOG(TRACE, "LINK", "Received CHIRP beacon from different group ID - discarding");
        return;
    }

    LOG(DEBUG, "LINK", "CHIRP beacon has matching group ID " + std::string(group_id_.toString().c_str()));

    // Read service id
    auto service_id = ServiceIdentifier(buffer[39]);

    // Read port number, network byte ordering - MSB first
    uint16_t port = static_cast<uint8_t>((int)buffer[41]) + static_cast<uint16_t>(((int)buffer[40]) << 8U);

    LOG(DEBUG,
        "LINK",
        "Received CHIRP beacon with type " + std::to_string((uint8_t)type) + " for service " +
            std::to_string((uint8_t)service_id) + " at port " + std::to_string(port));

    // Handle REQUEST beacons by sending the corresponding OFFER
    if(type == MessageType::REQUEST) {
        if(port != 0) {
            LOG(WARNING, "LINK", "Received REQUEST beacon with non-zero port number");
        }

        // Try to find a matching service and send offer
        for(const auto& service : registered_services_) {
            if(service.identifier == service_id) {
                LOG(TRACE, "LINK", "Found matching registered service, sending OFFER beacon");
                sendMessage(MessageType::OFFER, service, packet.remoteIP());
            }
        }
    } else {
        // Both OFFER and DEPART need to be passed to the service callback if we have any
        auto callback = service_callbacks_.find(service_id);
        if(callback != service_callbacks_.end()) {
            callback->second(type == MessageType::DEPART, packet.remoteIP(), port);
        }
    }
}

void CHIRPManager::sendMessage(MessageType type, RegisteredService service, IPAddress addr) {
    LOG(DEBUG,
        "LINK",
        "Sending CHIRP direct message of type " + std::to_string((uint8_t)type) + " for service " +
            std::to_string((uint8_t)service.identifier) + " at port " + std::to_string(service.port));

    // Prepare CHIRP beacon
    uint8_t buffer[CHIRP_MESSAGE_LENGTH];
    // Identifier
    memcpy(buffer, CHIRP_IDENTIFIER, 6);
    // Message type:
    memcpy(buffer + 6, &type, 1);
    // Group Id
    group_id_.getBytes(buffer + 7);
    // Host Id
    host_id_.getBytes(buffer + 23);
    // Service
    memcpy(buffer + 39, &service.identifier, 1);
    // Port
    auto port = service.port;
    // Swap bytes for network byte order:
    port = static_cast<uint16_t>((port << 8U) + (port >> 8U));
    memcpy(buffer + 40, &port, 2);

    AsyncUDPMessage msg;
    msg.write(buffer, CHIRP_MESSAGE_LENGTH);

    // Send unicast packet
    udp_.sendTo(msg, addr, CHIRP_PORT);
}

void CHIRPManager::sendMessage(MessageType type, RegisteredService service) {
    LOG(DEBUG,
        "LINK",
        "Sending CHIRP multicast message of type " + std::to_string((uint8_t)type) + " for service " +
            std::to_string((uint8_t)service.identifier) + " at port " + std::to_string(service.port));

    // Prepare CHIRP beacon
    uint8_t buffer[CHIRP_MESSAGE_LENGTH];
    // Identifier
    memcpy(buffer, CHIRP_IDENTIFIER, 6);
    // Message type:
    memcpy(buffer + 6, &type, 1);
    // Group Id
    group_id_.getBytes(buffer + 7);
    // Host Id
    host_id_.getBytes(buffer + 23);
    // Service
    memcpy(buffer + 39, &service.identifier, 1);
    // Port
    auto port = service.port;
    // Swap bytes for network byte order:
    port = static_cast<uint16_t>((port << 8U) + (port >> 8U));
    memcpy(buffer + 40, &port, 2);

    AsyncUDPMessage msg;
    msg.write(buffer, CHIRP_MESSAGE_LENGTH);

    // Send multicast packet
    udp_.sendTo(msg, CHIRP_MULTICAST_ADDR, CHIRP_PORT);
    // udp_.broadcastTo(buffer, CHIRP_MESSAGE_LENGTH, CHIRP_PORT);
}
