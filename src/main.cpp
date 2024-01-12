#include <array>
#include <set>
#include <string>

// Define log level:
#define DEBUGLOG_DEFAULT_LOG_LEVEL_TRACE
#include <DebugLog.h>

#include <MsgPack.h>
#include <ESP8266WiFi.h>
#include <ArduinoWiFiServer.h>

#include "zmtp.h"

const char* ssid = STASSID;
const char* password = STAPSK;

// Prepare one server listening to incoming subscriptions
ArduinoWiFiServer server(5556);

// Prepare list of clients for opened connections
std::array<WiFiClient, 8> clients;
std::array<std::set<std::string>, 8> subscribed;

void setup() {

    // Set up serial console
    Serial.begin(115200);

    Serial.println();
    Serial.print("Connecting to ");
    Serial.println(ssid);

    // Connecting to WiFi
    WiFi.begin(ssid, password);

    while (WiFi.status() != WL_CONNECTED) {
        delay(500);
        Serial.print(".");
    }

    // Start the server
    server.begin();

    IPAddress ip = WiFi.localIP();
    Serial.println();
    Serial.println("Connected to WiFi network.");
    Serial.print("To access the server, connect with Telnet client to ");
    Serial.print(ip);
    Serial.println(" 5556");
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

void log(const std::string& logmsg) {
    zmtp_msg_t msg = { 0 };
    strcpy(msg.data, logmsg.c_str());
    msg.size = logmsg.size();
    Serial.print("Log message: ");
    Serial.println(msg.data);

    for(byte i = 0; i < 8; i++) {
        // Skip if we have no client:
        if (!clients[i] || !clients[i].connected()) {
            continue;
        }

        // Skip if the client does not have a matching subscription:
        if(subscribed[i].find(logmsg.substr(0,4)) == subscribed[i].end()) {
            continue;
        }

        // Send message to this peer:
        zmtp_send(&clients[i], &msg);

        Serial.print("  - published to client ");
        Serial.println(i);
    }
}

static long time_last = 0;
static int msg_counter = 0;

void loop() {

    // Accept new clients as soon as they have sent their greeting
    WiFiClient new_client = server.accept();
    if(new_client) {
        Serial.print("New client!");
        for(byte i = 0; i < 8; i++) {
            if(!clients[i]) {
                Serial.print("Received connection from client ");
                Serial.print(i);
                Serial.print(" at ");
                Serial.print(new_client.remoteIP());
                Serial.print(":");
                Serial.println(new_client.remotePort());

                new_client.write(outgoing.signature, sizeof(outgoing.signature));
                new_client.write(outgoing.version, sizeof(outgoing.version));
                new_client.write(outgoing.mechanism, sizeof(outgoing.mechanism));
                new_client.write(outgoing.as_server, sizeof(outgoing.as_server));
                new_client.write(outgoing.filler, sizeof(outgoing.filler));

                // Read the greeting:
                char zBuf[256];
                int available = new_client.available();
                Serial.print(available);
                Serial.println(" bytes available to read");
                int iBytes = new_client.readBytes(zBuf, 64); //read data into zBuf
                print_bytes(iBytes, zBuf);

                // Woohoo we got a greeting.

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
                    Serial.println("Yes, this is a SUB peer");
                }

                // Once we "accept", the client is no longer tracked by the server, store it in list of clients
                clients[i] = new_client;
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
                subscribed[i].insert(topic);

                Serial.print("Client ");
                Serial.print(i);
                Serial.print(" subscribed to topic \"");
                Serial.print(topic.c_str());
                Serial.println("\"");
            } else if(msg.size >= 1 && msg.data[0] == 0) {
                std::string topic;
                topic.assign(msg.data + 1, msg.size - 1);

                auto it = subscribed[i].find(topic);
                if(it != subscribed[i].end()) {
                    subscribed[i].erase(it);
                }

                Serial.print("Client ");
                Serial.print(i);
                Serial.print(" unsubscribed from topic \"");
                Serial.print(topic.c_str());
                Serial.println("\"");
            }

        }
    }

    // Publish data!
    if ((millis() - time_last) > 1000) {
        time_last = millis();

        std::string msg1 = "This is test message #" + std::to_string(msg_counter++);
        log(msg1);

        std::string msg2 = "Thos shall we not go #" + std::to_string(msg_counter);
        log(msg2);

        std::string msg3 = "That is an pineapple #" + std::to_string(msg_counter);
        log(msg3);
    }

    // Stop any clients which disconnect
    for(byte i = 0; i < 8; i++) {
        if (clients[i] && !clients[i].connected()) {
            Serial.print("Disconnecting from client ");
            Serial.println(i);

            clients[i].stop();
            clients[i] = WiFiClient();
        }
    }
}
