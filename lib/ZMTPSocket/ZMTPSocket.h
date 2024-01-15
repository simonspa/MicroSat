#pragma once

#define DEBUGLOG_DEFAULT_LOG_LEVEL_TRACE
#include <DebugLog.h>

#include <ArduinoWiFiServer.h>

class ZMTPSocket {
protected:
    ZMTPSocket(uint16_t port) : publisher_(port) {};

    bool begin();

    WiFiClient query_clients();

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


    // Helper to receive ZMQ messages. First reads the message length and then accordingly many bytes
    static void zmtp_recv(WiFiClient* client, zmtp_msg_t *msg);
    // Helper to send ZMQ messages
    static void zmtp_send(WiFiClient* client, zmtp_msg_t *msg);

    // Print bytes from buffer verbatim
    static void print_bytes(int bytes, char* buf);
    // Print content of ZMQ message as bytes verbatim
    static void print_msg(zmtp_msg_t* msg);

private:

    // Server listening to incoming subscriptions
    ArduinoWiFiServer publisher_;
};