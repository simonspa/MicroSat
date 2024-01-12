#pragma once

#include <array>
#include <set>
#include <string>

#include "Arduino.h"
#include <ArduinoWiFiServer.h>
#include <NTPClient.h>

class CMDPPublisher {
    public:
        CMDPPublisher(uint16_t port, NTPClient* ntp_client = nullptr);

        bool begin();
        bool update();
        void log(const std::string& level, const std::string& logmsg);
    private:
        //  ZMTP 3.0 greeting (64 bytes)
        typedef struct {
            byte signature [10];
            byte version [2];
            byte mechanism [20];
            byte as_server [1];
            byte filler [31];
        } zmtp_greeting_t;

        //  ZMTP 2.0 or 3.0 short frame
        typedef struct {
            byte flags;
            byte size;
            char data [255];
        } zmtp_msg_t;

        void handle_connect();
        void handle_messages();
        void handle_disconnect();

        static void zmtp_recv(WiFiClient* client, zmtp_msg_t *msg);
        static void zmtp_send(WiFiClient* client, zmtp_msg_t *msg);

        static void print_bytes(int bytes, char* buf);
        static void print_msg(zmtp_msg_t* msg);

        // Server listening to incoming subscriptions
        ArduinoWiFiServer publisher_;

        // List of clients for opened connections
        std::array<WiFiClient, 8> clients_;
        std::array<std::set<std::string>, 8> subscriptions_;

        // NTP Client pointer
        NTPClient* time_client_;
};