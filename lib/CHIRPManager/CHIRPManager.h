/**
 * @file
 * @brief Minimalist Constellation CHIRP client
 *
 * @copyright Copyright (c) 2024 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#pragma once

#include <functional>
#include <map>
#include <set>
#include <stdint.h>
#include <string>

#include <MD5Builder.h>
#include <WiFiUdp.h>

#define CHIRP_MESSAGE_LENGTH 42
#define CHIRP_IDENTIFIER "CHIRP\x01"
#define CHIRP_PORT 7123
#define CHIRP_MULTICAST_ADDR IPAddress(239, 192, 7, 123)

/**
 * \class CHIRPManager
 * \brief Minimalist implementation of a CHIRP client
 *
 * \details This class implements a CHIRP client which can be used to send OFFER and DEPART beacons and react to REQUEST
 * beacons. It currently does *not* allow to send REQUEST beacons or react to DEPART beacons. This means the implementation
 * is limited to offering services but not consuming or discovering other services.
 */
class CHIRPManager {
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

    /**
     * \brief Constructor for a CHIRP manager
     *
     * \param udpclient UDP client to use for communication
     * \param group_name Name of the Constellation this host belongs to
     * \param host_name Name of this host as identified in the Constellation
     */
    CHIRPManager(WiFiUDP& udpclient, const std::string& group_name, const std::string& host_name);

    CHIRPManager(CHIRPManager const&) = delete;
    void operator=(CHIRPManager const&) = delete;

    /**
     * \brief Start the CHIRP manager
     * \details This method should be called in the setup() function of the main program.
     *
     * \return Boolean indicating the success of the operation
     */
    bool begin();

    /**
     * \brief Updating of the CHIRP manager
     * \details This method handles all outgoing and incoming CHIRP messages and therefore needs to be called in every
     * iteration of the main program loop() function.
     *
     * \return Boolean indicating the success of the operation
     */
    bool update();

    /**
     * \brief Register a service offered by the host in the manager
     *
     * \details Calling this function sends a CHIRP broadcast with OFFER type, and registers the service such that the
     * manager responds to CHIRP broadcasts with REQUEST type and the corresponding service identifier.
     *
     * \param service_id Service identifier of the offered service
     * \param port Port of the offered service
     * \retval true if the service was registered
     * \retval false if the service was already registered
     */
    bool RegisterService(ServiceIdentifier service_id, uint16_t port);

    /**
     * \brief Unregister a previously registered service offered by the host in the manager
     *
     * \details Calling this function sends a CHIRP broadcast with DEPART type and removes the service from the manager.
     *
     * \param service_id Service identifier of the previously offered service
     * \param port Port of the previously offered service
     * \retval true If the service was unregistered
     * \retval false If the service was never registered
     */
    bool UnregisterService(ServiceIdentifier service_id, uint16_t port);

    /**
     * \brief Unregisters all offered services registered in the manager
     *
     * \details Equivalent to calling `UnregisterService` for every registered service.
     */
    void UnregisterServices();

    /**
     * \brief Register a callback for incoming service beacons
     *
     * \param service_id Service identifier of the requested service
     * \param function Callback function to be processed when OFFER beacon for this service was received
     * \retval true if the callback was registered
     * \retval false if a callback for this service was already registered
     */
    bool RegisterCallback(ServiceIdentifier service_id, std::function<void(bool, IPAddress, uint16_t)> function);

    /**
     * \brief Unregister a previously registered service callback
     *
     * \details Calling this function removes the callback for incoming OFFER beacons for the given service from the manager.
     *
     * \param service_id Service identifier of the previously registered callback
     * \retval true If the callback was unregistered
     * \retval false If the callback was never registered
     */
    bool UnregisterCallback(ServiceIdentifier service_id);

    /**
     * \brief Unregisters all callbacks registered in the manager
     *
     * \details Equivalent to calling `UnregisterCallback` for every registered callback.
     */
    void UnregisterCallbacks();

private:
    /**
     * \brief Send a CHIRP message as multicast
     *
     * \param type CHIRP message type
     * \param service Service with identifier and port
     */
    void send_message(MessageType type, RegisteredService service);

    /**
     * \brief Send a CHIRP message directly
     *
     * \param type CHIRP message type
     * \param service Service with identifier and port
     * \param addr Remote IP address to send packet to
     */
    void send_message(MessageType type, RegisteredService service, IPAddress addr);

    /**
     * \brief Receive and process a CHIRP broadcast
     *
     * \details This method will process received CHIRP broadcast messages such as REQUESTs and respond with appropriate
     * CHIRP messages
     *
     * \retval true If a CHIRP beacon was received and processed correctly
     * \retval false If no CHIRP beacon was received or it was malformed
     */
    bool receive_messages();

    /** Set of registered services */
    std::set<RegisteredService> registered_services_;

    /** Service callbacks for incoming OFFER beacons */
    std::map<ServiceIdentifier, std::function<void(bool, IPAddress, uint16_t)>> service_callbacks_;

    /** UDP client used for communication */
    WiFiUDP* udpclient_ {nullptr};

    // Identifier for this host, MD5-hashed group and host ids
    MD5Builder group_id_;
    MD5Builder host_id_;
};
