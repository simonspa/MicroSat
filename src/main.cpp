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

void loop() {

    // Accept any new client without requiring them to send data first
    WiFiClient new_client = server.accept();
    if(new_client) {
        for(byte i = 0; i < 8; i++) {
            if(!clients[i]) {
                Serial.print("Received connection from client ");
                Serial.print(i);
                Serial.print(" at ");
                Serial.print(new_client.remoteIP());
                Serial.print(":");
                Serial.println(new_client.remotePort());

                auto bytes_written = new_client.write(outgoing.signature, 10);
                Serial.print(bytes_written);
                Serial.println(" bytes written");

                Serial.println(new_client.available());

                // Once we "accept", the client is no longer tracked by the server, store it in list of clients
                clients[i] = new_client;
                break;
            }
        }
    }

    // Stop any clients which disconnect
    for(byte i = 0; i < 8; i++) {
        if (clients[i] && !clients[i].connected()) {
            Serial.print("Disconnecting from client ");
            Serial.println(i);

            Serial.println(clients[i].available());

            clients[i].stop();
            Serial.println(clients[i].available());

            // FIXME produces crash - but without we have a disconnected lingering client in the array
            clients[i].~WiFiClient();
        }
    }
}
