/**
 * @file
 * @brief MicroSat Asynchronous CHIRP Manager
 *
 * @copyright Copyright (c) 2024-2026 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#pragma once

#include <Arduino.h>
#include <MD5Builder.h>

// AsyncUDP is available on both ESP8266 and ESP32
#ifdef ESP32
#include <AsyncUDP.h>
#include <WiFi.h>
#else
#include <ESP8266WiFi.h>
#include <ESPAsyncUDP.h>
#endif

#include <functional>
#include <map>
#include <set>
#include <string>

// CHIRP protocol constants
constexpr uint8_t CHIRP_TTL = 8;
constexpr uint16_t CHIRP_PORT = 7123;
constexpr size_t CHIRP_MESSAGE_LENGTH = 42;
constexpr char CHIRP_IDENTIFIER[6] = {'C', 'H', 'I', 'R', 'P', '\x01'};

// Multicast address for CHIRP
const IPAddress CHIRP_MULTICAST_ADDR(239, 192, 7, 123); // 239.255.L.C

/**
 * @class CHIRPManager
 * @brief Minimalist asynchronous implementation of a CHIRP client
 *
 * @details This class implements a CHIRP client which can be used to send OFFER and DEPART beacons and react to REQUEST
 * beacons.
 */
class CHIRPManager {
public:
    /** CHIRP message type */
    enum class MessageType : uint8_t {
        /** A message with REQUEST type indicates that CHIRP hosts should reply with an OFFER */
        REQUEST = '\x01',

        /** A message with OFFER type indicates that service is available */
        OFFER = '\x02',

        /** A message with DEPART type indicates that a service is no longer available */
        DEPART = '\x03',
    };

public:
    /** CHIRP service identifier */
    enum class ServiceIdentifier : uint8_t {
        /** The CONTROL service identifier indicates a CSCP (Constellation Satellite Control Protocol) service */
        CONTROL = '\x01',

        /** The HEARTBEAT service identifier indicates a CHBP (Constellation Heartbeat Broadcasting Protocol) service */
        HEARTBEAT = '\x02',

        /** The MONITORING service identifier indicates a CMDP (Constellation Monitoring Distribution Protocol) service */
        MONITORING = '\x03',

        /** The DATA service identifier indicates a CDTP (Constellation Data Transmission Protocol) service */
        DATA = '\x04',
    };

    /** A service offered by the host and announced by the :cpp:class:`Manager` */
    struct RegisteredService {
        /** Service identifier of the offered service */
        ServiceIdentifier identifier;

        /** Port of the offered service */
        uint16_t port;

        bool operator<(const RegisteredService& other) const;
    };

    /* Service callback: (is_depart, ip_address, port) */
    using ServiceCallback = std::function<void(bool, IPAddress, uint16_t)>;

    /**
     * @brief Constructor for a CHIRP manager
     *
     * @param group_name Name of the Constellation this host belongs to
     * @param host_name Name of this host as identified in the Constellation
     */
    CHIRPManager(const std::string& group_name, const std::string& host_name);
    ~CHIRPManager();

    /**
     * @brief Start the CHIRP manager
     * @details This method should be called in the setup() function of the main program.
     *
     * @return Boolean indicating the success of the operation
     */
    bool begin();

    /**
     * @brief Register a service offered by the host in the manager
     *
     * @details Calling this function sends a CHIRP broadcast with OFFER type, and registers the service such that the
     * manager responds to CHIRP broadcasts with REQUEST type and the corresponding service identifier.
     *
     * @param service_id Service identifier of the offered service
     * @param port Port of the offered service
     * @retval true if the service was registered
     * @retval false if the service was already registered
     */
    bool RegisterService(ServiceIdentifier service_id, uint16_t port);

    /**
     * @brief Unregister a previously registered service offered by the host in the manager
     *
     * @details Calling this function sends a CHIRP broadcast with DEPART type and removes the service from the manager.
     *
     * @param service_id Service identifier of the previously offered service
     * @param port Port of the previously offered service
     * @retval true If the service was unregistered
     * @retval false If the service was never registered
     */
    bool UnregisterService(ServiceIdentifier service_id, uint16_t port);

    /**
     * @brief Unregisters all offered services registered in the manager
     *
     * @details Equivalent to calling `UnregisterService` for every registered service.
     */
    void UnregisterServices();

    /**
     * @brief Register a callback for incoming service beacons
     *
     * @param service_id Service identifier of the requested service
     * @param callback Callback function to be processed when OFFER beacon for this service was received
     * @retval true if the callback was registered
     * @retval false if a callback for this service was already registered
     */
    bool RegisterCallback(ServiceIdentifier service_id, ServiceCallback callback);

    /**
     * @brief Unregister a previously registered service callback
     *
     * @details Calling this function removes the callback for incoming OFFER beacons for the given service from the manager.
     *
     * @param service_id Service identifier of the previously registered callback
     * @retval true If the callback was unregistered
     * @retval false If the callback was never registered
     */
    bool UnregisterCallback(ServiceIdentifier service_id);

    /**
     * @brief Unregisters all callbacks registered in the manager
     *
     * @details Equivalent to calling `UnregisterCallback` for every registered callback.
     */
    void UnregisterCallbacks();

private:
    /**
     * @brief Receive and process CHIRP broadcast messages
     *
     * @details This method will process received CHIRP broadcast messages such as REQUESTs and respond with appropriate
     * CHIRP messages asynchronously
     */
    void onPacket(AsyncUDPPacket& packet);

    /**
     * @brief Send a CHIRP message as multicast
     *
     * @param type CHIRP message type
     * @param service Service with identifier and port
     */
    void sendMessage(MessageType type, RegisteredService service);

    /**
     * @brief Send a CHIRP message directly as unicast
     *
     * @param type CHIRP message type
     * @param service Service with identifier and port
     * @param addr Remote IP address to send packet to
     */
    void sendMessage(MessageType type, RegisteredService service, IPAddress addr);

private:
    // Group and host identifiers
    MD5Builder group_id_;
    MD5Builder host_id_;

    // AsyncUDP instance
    AsyncUDP udp_;

    // Registered services (services we provide)
    std::set<RegisteredService> registered_services_;

    // Service callbacks (services we're looking for)
    std::map<ServiceIdentifier, ServiceCallback> service_callbacks_;
};
