/**
 * @file
 * @brief MicroSat executable
 *
 * @copyright Copyright (c) 2024 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#include "config.h"

#include <string>

// Define log level:
#define DEBUGLOG_DEFAULT_LOG_LEVEL_DEBUG
#include <DebugLog.h>

#if defined(ESP8266)
#include <ESP8266WiFi.h>
#elif defined(ESP32)
#include <WiFi.h>
#else
#error "Detected neither ESP8266 nor ESP32"
#endif

#include <TimeLib.h>

#include <log.h>

#include <CHIRPManager.h>
#include <MySatellite.h>

#include <NTPClient.h>
#include <WiFiUdp.h>

// Prepare canonical name:
std::string canonicalname = "MicroSat." + hostname;

// Prepare NTP client to get current time
WiFiUDP ntpUDP;
NTPClient timeClient(ntpUDP);

WiFiUDP chirpUDP;
CHIRPManager chirper(chirpUDP, groupname, canonicalname);

MySatellite satellite(canonicalname);

void setup() {

    // Set up serial console
    Serial.begin(115200);

    Serial.println();
    LOGS(INFO, "Connecting to " + wifi_ssid);

    // Connecting to WiFi in station-mode only
    WiFi.mode(WIFI_STA);
    WiFi.setHostname(canonicalname.c_str());
    WiFi.begin(wifi_ssid.c_str(), wifi_password);

    while(WiFi.status() != WL_CONNECTED) {
        delay(500);
        Serial.print(".");
    }
    Serial.println();

    // Start NTP client
    timeClient.begin();
    timeClient.update();
    setTime(timeClient.getEpochTime());

    // Start satellite
    satellite.begin();

    // Start the CHIRP manager:
    chirper.begin();

    // Register services - this also sends the OFFER CHIRP beacons
    chirper.RegisterService(CHIRPManager::ServiceIdentifier::MONITORING, CMDPPublisher::getPort());
    chirper.RegisterService(CHIRPManager::ServiceIdentifier::CONTROL, satellite.getCommandPort());
    chirper.RegisterService(CHIRPManager::ServiceIdentifier::HEARTBEAT, satellite.getHeartbeatPort());
    chirper.RegisterCallback(CHIRPManager::ServiceIdentifier::HEARTBEAT, satellite.getHeartbeatCallback());

    const auto ipaddress = std::string(WiFi.localIP().toString().c_str());
    LOGS(INFO, "Connected to WiFi network " + wifi_ssid);
    LOGS(INFO, "To connect, send a CHIRP request beacon to obtain the endpoint information");
    LOGS(INFO, "Alternatively, connect directly to " + ipaddress + " with the following ports:");
    LOGS(INFO, "CMDP: " + std::to_string(CMDPPublisher::getPort()));
    LOGS(INFO, "CSCP: " + std::to_string(satellite.getCommandPort()));
    LOGS(INFO, "CHP:  " + std::to_string(satellite.getHeartbeatPort()));
}

void loop() {
    // Update local time
    timeClient.update();
    setTime(timeClient.getEpochTime());

    // Process CHIRP requests:
    chirper.update();

    // Run satellite & state machine
    satellite.update();
}
