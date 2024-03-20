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

#include <CHIRPManager.h>
#include <CMDPPublisher.h>
#include <MySatellite.h>

#include <NTPClient.h>
#include <WiFiUdp.h>

// Prepare canonical name:
std::string canonicalname = "microsat." + hostname;

// Prepare NTP client to get current time
WiFiUDP ntpUDP;
NTPClient timeClient(ntpUDP);

WiFiUDP chirpUDP;
CHIRPManager chirper(chirpUDP, groupname, canonicalname);

MySatellite satellite(canonicalname, &timeClient);

void setup() {

    // Prepare one server listening to incoming subscriptions
    CMDPPublisher::init(canonicalname, &timeClient);

    // Set up serial console
    Serial.begin(115200);

    Serial.println();
    LOG_INFO("Connecting to ", wifi_ssid);

    // Connecting to WiFi
    WiFi.setHostname(canonicalname.c_str());
    WiFi.begin(wifi_ssid, wifi_password);

    while(WiFi.status() != WL_CONNECTED) {
        delay(500);
        Serial.print(".");
    }

    IPAddress ip = WiFi.localIP();
    Serial.println();

    // Start NTP client
    timeClient.begin();

    // Start the server
    CMDPPublisher::begin();

    // Start satellite
    satellite.begin();

    // Start the CHIRP manager:
    chirper.begin();

    // Register services - this also sends the OFFER CHIRP beacons
    chirper.RegisterService(CHIRPManager::ServiceIdentifier::MONITORING, CMDPPublisher::getPort());
    chirper.RegisterService(CHIRPManager::ServiceIdentifier::CONTROL, satellite.getCommandPort());
    chirper.RegisterService(CHIRPManager::ServiceIdentifier::HEARTBEAT, satellite.getHeartbeatPort());
    chirper.RegisterCallback(CHIRPManager::ServiceIdentifier::HEARTBEAT, satellite.getHeartbeatCallback());

    LOG_INFO("Connected to WiFi network", wifi_ssid);
    LOG_INFO("To connect, send a CHIRP request beacon to obtain the endpoint information");
    LOG_INFO("Alternatively, connect directly to ", ip, "with the following ports:");
    LOG_INFO("CMDP:", CMDPPublisher::getPort());
    LOG_INFO("CSCP:", satellite.getCommandPort());
}

static long time_last = 0;
static int msg_counter = 0;

void loop() {
    // Update local time
    timeClient.update();

    // Process CHIRP requests:
    bool chup = chirper.update();

    bool csup = satellite.update();

    // Update subscriptions etc
    CMDPPublisher::update();

    // Publish data!
    if((millis() - time_last) > 1000) {
        time_last = millis();

        CMDPLOG(INFO, "SATELLITE", "This is test message #" + std::to_string(++msg_counter));
        CMDPLOG(WARNING, "Those shall we not go #" + std::to_string(++msg_counter));
        CMDPLOG(STATUS, "That is an pineapple #" + std::to_string(++msg_counter));
        CMDPLOG(TRACE, "I'm tracing things. How often? Like #" + std::to_string(++msg_counter));
    }
}
