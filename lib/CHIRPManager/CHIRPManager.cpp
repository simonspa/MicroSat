/**
 * @file
 * @brief MicroSat CHIRP client implementation
 *
 * @copyright Copyright (c) 2024 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#include "CHIRPManager.h"

#if defined(ESP8266)
#include <ESP8266WiFi.h>
#elif defined(ESP32)
#include <WiFi.h>
#else
#error "Detected neither ESP8266 nor ESP32"
#endif

#include <Arduino.h>
#include <lwip/igmp.h>
#include <lwip/ip_addr.h>

#include "log.h"

MD5Builder md5(std::string str) {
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

bool CHIRPManager::begin() {
    LOG(TRACE,
        "LINK",
        "Starting multicast client on " + std::string(WiFi.localIP().toString().c_str()) + ", Multicast to " +
            std::string(CHIRP_MULTICAST_ADDR.toString().c_str()) + ":" + std::to_string(CHIRP_PORT));
    udpclient_.beginMulticast(WiFi.localIP(), CHIRP_MULTICAST_ADDR, CHIRP_PORT);

    // We need to manually join the defined multicast group
    ip_addr_t multicast_addr;
    multicast_addr.addr = static_cast<uint32_t>(CHIRP_MULTICAST_ADDR);
    if(igmp_joingroup(IP_ADDR_ANY, &multicast_addr) != ERR_OK) {
        LOG(DEBUG, "LINK", "Issue joining multicast group");
    }

    return true;
}

bool CHIRPManager::update() {
    return receive_messages();
}

bool CHIRPManager::RegisterService(ServiceIdentifier service_id, uint16_t port) {
    const RegisteredService service {service_id, port};

    const auto insert_ret = registered_services_.insert(service);
    const bool actually_inserted = insert_ret.second;

    if(actually_inserted) {
        send_message(MessageType::OFFER, service);
    }
    return actually_inserted;
}

bool CHIRPManager::UnregisterService(ServiceIdentifier service_id, uint16_t port) {
    const RegisteredService service {service_id, port};

    const auto erase_ret = registered_services_.erase(service);
    const bool actually_erased = erase_ret > 0;

    if(actually_erased) {
        send_message(MessageType::DEPART, service);
    }
    return actually_erased;
}

void CHIRPManager::UnregisterServices() {
    for(auto service : registered_services_) {
        send_message(MessageType::DEPART, service);
    }
    registered_services_.clear();
}

bool CHIRPManager::RegisterCallback(ServiceIdentifier service_id, std::function<void(bool, IPAddress, uint16_t)> function) {
    const auto insert_ret = service_callbacks_.insert({service_id, function});
    const bool actually_inserted = insert_ret.second;

    if(actually_inserted) {
        // Send a REQUEST beacon for this service:
        const RegisteredService service {service_id, 0};
        send_message(MessageType::REQUEST, service);
    }
    return actually_inserted;
}

bool CHIRPManager::UnregisterCallback(ServiceIdentifier service_id) {
    auto removed = service_callbacks_.erase(service_id);
    return !static_cast<bool>(removed);
}

void CHIRPManager::UnregisterCallbacks() {
    service_callbacks_.clear();
}

bool CHIRPManager::receive_messages() {
    auto packet_size = udpclient_.parsePacket();
    if(!packet_size) {
        return false;
    }
    LOG(TRACE, "LINK", "Received UDP packet via " + std::string(udpclient_.destinationIP().toString().c_str()));

    if(packet_size != CHIRP_MESSAGE_LENGTH) {
        LOG(TRACE, "LINK", "Received UDP packet with incorrect length " + std::to_string(packet_size) + "- discarding");
        return false;
    }

    // Read packet from buffer
    LOG(TRACE,
        "LINK",
        "Received UDP packet of size " + std::to_string(packet_size) + " from " +
            std::string(udpclient_.remoteIP().toString().c_str()));
    uint8_t buffer[CHIRP_MESSAGE_LENGTH];
    udpclient_.read(buffer, CHIRP_MESSAGE_LENGTH);

    // Verify the incoming packet:
    if(memcmp(buffer, CHIRP_IDENTIFIER, 6)) {
        LOG(TRACE, "LINK", "Received UDP packet with incorrect protocol identifier - discarding");
        return false;
    }
    LOG(TRACE, "LINK", "Received CHIRP beacon with identifier " + std::string(CHIRP_IDENTIFIER));

    // Read message type:
    auto type = MessageType(buffer[6]);

    // Compare group ID:
    byte my_group[16];
    group_id_.getBytes(my_group);
    if(memcmp(buffer + 7, my_group, 16)) {
        LOG(TRACE, "LINK", "Received CHIRP beacon from different group ID - discarding");
        return true;
    }
    LOG(DEBUG, "LINK", "CHIRP beacon has matching group ID " + std::string(group_id_.toString().c_str()));

    // Read service id:
    auto service_id = ServiceIdentifier(buffer[39]);

    // Read port number, network byte ordering - MSB first
    uint16_t port = static_cast<std::uint8_t>((int)buffer[41]) + static_cast<std::uint16_t>(((int)buffer[40]) << 8U);
    LOG(DEBUG,
        "LINK",
        "Received CHIRP beacon with type " + std::to_string((uint8_t)type) + " for service " +
            std::to_string((uint8_t)service_id) + " at port " + std::to_string(port));

    // Handle REQUEST beacons by sending the corresponding OFFER
    if(type == MessageType::REQUEST) {
        if(port != 0) {
            LOG(WARNING, "LINK", "Received REQUEST beacon with non-zero port number");
        }

        // Try to find a matching service and send offer:
        for(const auto& service : registered_services_) {
            if(service.identifier == service_id) {
                LOG(TRACE, "LINK", "Found matching registered service, sending OFFER beacon");
                send_message(MessageType::OFFER, service, udpclient_.remoteIP());
            }
        }
        return true;
    } else {
        // Both OFFER and DEPART need to be passed to the service callback if we have any:
        auto callback = service_callbacks_.find(service_id);
        if(callback != service_callbacks_.end()) {
            callback->second(type == MessageType::DEPART, udpclient_.remoteIP(), port);
        }
    }
    return true;
}

void CHIRPManager::send_message(MessageType type, RegisteredService service, IPAddress addr) {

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

    // Wrap sending the packet to broadcast address:
    udpclient_.beginPacket(addr, CHIRP_PORT);
    udpclient_.write(buffer, CHIRP_MESSAGE_LENGTH);
    udpclient_.endPacket();
}

void CHIRPManager::send_message(MessageType type, RegisteredService service) {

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

    // Wrap sending the packet to broadcast address:
    udpclient_.beginPacketMulticast(CHIRP_MULTICAST_ADDR, CHIRP_PORT, WiFi.localIP(), 8);
    udpclient_.write(buffer, CHIRP_MESSAGE_LENGTH);
    const auto response = udpclient_.endPacket();
    if(response != 1) {
        LOG(DEBUG, "LINK", "Sending multicast packet failed");
    }
}
