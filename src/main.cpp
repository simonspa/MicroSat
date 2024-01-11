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
WiFiClient clients[8];
bool subscribed[8];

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
                // flags (4)
                // msg size (25),
                // command size (5) and command (READY)
                // property size (11) and property (Socket-Type)
                // filler (3x 0), value size (3) and value (PUB)
                zmtp_msg_t handshake = { 0 };
                handshake.flags = 0x4; //command
                handshake.size = 25;
                memcpy(handshake.data, "\x05\x52\x45\x41\x44\x59\x0B\x53\x6F\x63\x6B\x65\x74\x2D\x54\x79\x70\x65\x00\x00\x00\x03\x50\x55\x42", 25);

                // const char handshake[27] = {0x04,
                // 0x19,
                // 0x05,0x52,0x45,0x41,0x44,0x59,
                // 0x0B,0x53,0x6F,0x63,0x6B,0x65,0x74,0x2D,0x54,0x79,0x70,0x65,
                // 0x00,0x00,0x00,0x03,0x50,0x55,0x42};
                zmtp_send(&new_client, &handshake);
                // new_client.write(handshake, sizeof(handshake) + 2);

                // Read handshake from subscriber
                iBytes = new_client.readBytes(zBuf, 27); //read data into zBuf
                print_bytes(iBytes, zBuf);

                // Read subscription message
                zmtp_msg_t msg = { 0 };
                zmtp_recv (&new_client, &msg);
                print_bytes(msg.size, msg.data);
                if(msg.size == 1 && msg.data[0] == 1) {
                    Serial.println("Received subscription command");
                    subscribed[i] = true;
                }

                // Once we "accept", the client is no longer tracked by the server, store it in list of clients
                clients[i] = new_client;
                break;
            }
        }
    }

    // Publish data!
    if ((millis() - time_last) > 1000) {
        time_last = millis();

        for(byte i = 0; i < 8; i++) {
            // Skip if we have no client or it has not subscribed:
            if (!clients[i] || !clients[i].connected() || !subscribed[i]) {
                continue;
            }

            // Check if there is a message waiting:
            int available = clients[i].available();
            if(available) {
                Serial.print(available);
                Serial.println(" available bytes");
            }

            Serial.print("Let's publish to client ");
            Serial.println(i);

            zmtp_msg_t msg = { 0 };
            sprintf(msg.data, "zMessage-%04d", msg_counter++);
            msg.size = 13;
            zmtp_send(&clients[i], &msg);
            Serial.println(msg.data);
        }
    }

    // Stop any clients which disconnect
    for(byte i = 0; i < 8; i++) {
        if (clients[i] && !clients[i].connected()) {
            Serial.print("Disconnecting from client ");
            Serial.println(i);

            clients[i].stop();

            // FIXME produces crash - but without we have a disconnected lingering client in the array
            clients[i] = WiFiClient();
        }
    }
}
