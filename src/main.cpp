#include <array>
#include <map>
#include <set>
#include <string>

// Define log level:
#define DEBUGLOG_DEFAULT_LOG_LEVEL_TRACE
#include <DebugLog.h>

#include <MsgPack.h>
#include <ESP8266WiFi.h>
#include <ArduinoWiFiServer.h>
#include <NTPClient.h>
#include <WiFiUdp.h>

#include "zmtp.h"

const char* ssid = STASSID;
const char* password = STAPSK;

std::string hostname = "esp8266satellite";

// Prepare NTP client to get current time
WiFiUDP ntpUDP;
NTPClient timeClient(ntpUDP);

// Prepare one server listening to incoming subscriptions
ArduinoWiFiServer server(5556);

// Prepare list of clients for opened connections
std::array<WiFiClient, 8> clients;
std::array<std::set<std::string>, 8> subscriptions;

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

    // Start the server
    server.begin();

    IPAddress ip = WiFi.localIP();
    Serial.println();
    LOG_INFO("Connected to WiFi network.");
    LOG_INFO("To access the server, connect with ZMQ SUB client to ", ip, ": 5556");

    // Start NTP client
    timeClient.begin();
}

void print_bytes(int bytes, char* buf) {
    if (bytes) {
        Serial.printf("[%02d] ", bytes);
        for (int i=0;i<bytes;i++) {
            Serial.printf("|%02X", buf[i]);
        }
        Serial.println("|");
    }
}

void print_msg(zmtp_msg_t* msg) {
    print_bytes(msg->size, msg->data);
}

void log(const std::string& level, const std::string& logmsg) {
    // First frame: topic
    std::string topic = "LOG/" + level;
    zmtp_msg_t msg_topic { 0 };
    strcpy(msg_topic.data, topic.c_str());
    msg_topic.size = topic.size();
    msg_topic.flags = '\x1'; // SNDMORE

    // Second frame: header, msgpack
    zmtp_msg_t msg_header { 0 };
    MsgPack::str_t protocol = "CMDP\01";
    MsgPack::str_t sender = WiFi.hostname();
    MsgPack::object::timespec timestamp = {
        .tv_sec  = timeClient.getEpochTime(), /* int64_t  */
        .tv_nsec = 0  /* uint32_t */
    };
    MsgPack::map_t<MsgPack::str_t, MsgPack::str_t> tags{{"one", "hm"}, {"two", "maybe"}, {"three", "tomorrow"}};

    // serialize to msgpack
    MsgPack::Packer packer;
    packer.serialize(protocol, sender, timestamp, tags);
    memcpy(msg_header.data, packer.data(), packer.size());
    msg_header.size = packer.size();
    msg_header.flags = '\x1'; // SNDMORE

    // Third frame: message    zmtp_msg_t msg = { 0 };
    zmtp_msg_t msg_message { 0 };
    strcpy(msg_message.data, logmsg.c_str());
    msg_message.size = logmsg.size();
    LOG_INFO("Logging message:", msg_message.data);

    for(byte i = 0; i < 8; i++) {
        // Skip if we have no client:
        if (!clients[i] || !clients[i].connected()) {
            continue;
        }

        // Skip if the client does not have a matching subscription:
        auto pos = std::find_if(subscriptions[i].begin(), subscriptions[i].end(), [topic](auto const &s) { return (topic.rfind(s, 0) == 0); });
        if(pos == subscriptions[i].end()) {
            continue;
        }

        // Send multimessage to this peer:
        zmtp_send(&clients[i], &msg_topic);
        zmtp_send(&clients[i], &msg_header);
        zmtp_send(&clients[i], &msg_message);

        LOG_DEBUG("  - published to client", i);
    }
}

static long time_last = 0;
static int msg_counter = 0;

void loop() {
    // Update local time
    timeClient.update();

    // Accept new clients as soon as they have sent their greeting
    WiFiClient new_client = server.accept();
    if(new_client) {
        for(byte i = 0; i < 8; i++) {
            if(!clients[i]) {
                // Make sure we clear old subscriptions:
                subscriptions[i].clear();

                LOG_INFO("Received connection from client", i, "at", new_client.remoteIP(), ":", new_client.remotePort());

                // Send greeting
                new_client.write(outgoing.signature, sizeof(outgoing.signature));
                new_client.write(outgoing.version, sizeof(outgoing.version));
                new_client.write(outgoing.mechanism, sizeof(outgoing.mechanism));
                new_client.write(outgoing.as_server, sizeof(outgoing.as_server));
                new_client.write(outgoing.filler, sizeof(outgoing.filler));

                // Read the greeting, 64 bits
                char zBuf[256];
                int iBytes = new_client.readBytes(zBuf, 64);
                print_bytes(iBytes, zBuf);

                // Do NULL security handshake:
                zmtp_msg_t handshake = { 0 };
                handshake.flags = 0x4; //command
                handshake.size = 25;
                // Message content:
                // command size (5) and command ("READY")
                // property size (11) and property ("Socket-Type")
                // filler (3x 0), value size (3) and value ("PUB")
                memcpy(handshake.data, "\x05\x52\x45\x41\x44\x59\x0B\x53\x6F\x63\x6B\x65\x74\x2D\x54\x79\x70\x65\x00\x00\x00\x03\x50\x55\x42", 25);
                zmtp_send(&new_client, &handshake);

                // Read handshake from subscriber
                zmtp_recv(&new_client, &handshake);
                print_msg(&handshake);
                if(handshake.size == 25 && handshake.data[22] == 'S' && handshake.data[23] == 'U' && handshake.data[24] == 'B') {
                    LOG_INFO("Verified that remote peer is SUB socket, accepting.");
                    clients[i] = new_client;
                }

                break;
            }
        }
    }

    // Work with any client that wants something
    for(byte i = 0; i < 8; i++) {
        if (clients[i] && clients[i].connected() && clients[i].available()) {
            // Read message
            zmtp_msg_t msg = { 0 };
            zmtp_recv (&clients[i], &msg);
            print_msg(&msg);

            // Do something with the messages:
            if(msg.size >= 1 && msg.data[0] == 1) {
                std::string topic;
                topic.assign(msg.data + 1, msg.size - 1);
                subscriptions[i].insert(topic);

                LOG_INFO("Client", i, "subscribed to topic: ", topic.c_str());
            } else if(msg.size >= 1 && msg.data[0] == 0) {
                std::string topic;
                topic.assign(msg.data + 1, msg.size - 1);

                auto it = subscriptions[i].find(topic);
                if(it != subscriptions[i].end()) {
                    subscriptions[i].erase(it);
                }

                LOG_INFO("Client", i, "unsubscribed from topic: ", topic.c_str());
            }

        }
    }

    // Publish data!
    if ((millis() - time_last) > 1000) {
        time_last = millis();

        std::string msg1 = "This is test message #" + std::to_string(msg_counter++);
        log("INFO", msg1);

        std::string msg2 = "Thos shall we not go #" + std::to_string(msg_counter);
        log("INFO", msg2);

        std::string msg3 = "That is an pineapple #" + std::to_string(msg_counter);
        log("INFO", msg3);
    }

    // Stop any clients which disconnect
    for(byte i = 0; i < 8; i++) {
        if (clients[i] && !clients[i].connected()) {
            LOG_INFO("Disconnecting from client", i);

            clients[i].stop();
            subscriptions[i].clear();
            clients[i] = WiFiClient();
        }
    }
}
