/**
 * @file
 * @brief ZMTP Client implementation, dressing the WiFi client with additional functionality
 *
 * @copyright Copyright (c) 2024 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#pragma once

#include <string>

#if defined(ESP8266)
#include <ArduinoWiFiServer.h>
#include <ESP8266WiFi.h>
using ZServer = ArduinoWiFiServer;
using ZClient = WiFiClient;
#elif defined(ESP32)
#include <WiFi.h>
#include <WiFiServer.h>
using ZServer = WiFiServer;
using ZClient = WiFiClient;
#else
#error "Detected neither ESP8266 nor ESP32"
#endif

class ZMTPClient : public ZClient {
public:
    ZMTPClient() = default;
    ZMTPClient(const ZClient& other);

    int connect(IPAddress ip, uint16_t port) override;

    /**
     * \brief Helper to check if this client used to be active but has disconnected meanwhile
     * \details Unfortunately clients seem to vanish without requiring an explicit stopping. This means we need another way
     *          to detect if the client has actively disconnected. We use an explicit active flag to keep track of its
     *          previous state and compare it to the current connection status
     * \return True if this client has disconnected
     */
    bool disconnected();

    /**
     * \brief Helper to indicate whether this socket has ever been active
     * \return True if this socket has or had a connection, false otherwise
     */
    bool active() const;

    bool hasName() const;
    void setName(const std::string& name);
    const std::string& getName() const;
    const std::string& getEndpoint() const;

private:
    bool active_ {false};
    std::string name_ {};
    bool has_name_ {false};
    std::string endpoint_ {};
};
