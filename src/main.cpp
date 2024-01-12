#include <string>

// Define log level:
#define DEBUGLOG_DEFAULT_LOG_LEVEL_INFO
#include <DebugLog.h>

#include <ESP8266WiFi.h>
#include <NTPClient.h>
#include <WiFiUdp.h>
#include <CMDPPublisher.h>

const char* ssid = STASSID;
const char* password = STAPSK;

std::string hostname = "esp8266satellite";

// Prepare NTP client to get current time
WiFiUDP ntpUDP;
NTPClient timeClient(ntpUDP);

// Prepare one server listening to incoming subscriptions
CMDPPublisher logger(5556, &timeClient);

void setup() {

    // Set up serial console
    Serial.begin(115200);

    Serial.println();
    LOG_INFO("Connecting to ", ssid);

    // Connecting to WiFi
    WiFi.setHostname(hostname.c_str());
    WiFi.begin(ssid, password);

    while (WiFi.status() != WL_CONNECTED) {
        delay(500);
        Serial.print(".");
    }


    IPAddress ip = WiFi.localIP();
    Serial.println();
    LOG_INFO("Connected to WiFi network.");
    LOG_INFO("To access the server, connect with ZMQ SUB client to ", ip, ": 5556");

    // Start NTP client
    timeClient.begin();

    // Start the server
    logger.begin();
}

static long time_last = 0;
static int msg_counter = 0;

void loop() {
    // Update local time
    timeClient.update();

    // Update subscriptions etc
    logger.update();

    // Publish data!
    if ((millis() - time_last) > 1000) {
        time_last = millis();

        logger.log(CMDPPublisher::Level::INFO, "This is test message #" + std::to_string(msg_counter++));
        logger.log(CMDPPublisher::Level::WARNING, "Thos shall we not go #" + std::to_string(msg_counter));
        logger.log(CMDPPublisher::Level::STATUS, "That is an pineapple #" + std::to_string(msg_counter));
    }
}
