#pragma once

#define DEBUGLOG_DEFAULT_LOG_LEVEL_TRACE
#include <DebugLog.h>

#if defined(ESP8266)
#include <ArduinoWiFiServer.h>
using ZServer = ArduinoWiFiServer;
using ZClient = WiFiClient;
#elif defined(ESP32)
#include <WiFiServer.h>
using ZServer = WiFiServer;
using ZClient = WiFiClient;
#else
#error "Detected neither ESP8266 nor ESP32"
#endif

class ZMTPSocket {
protected:
    /**
     * \brief Constructor which takes a defined port to listen for messages on
     *
     * \param port Port to listen on for incoming ZMTP3 messages
     */
    explicit ZMTPSocket(uint16_t port) : port_(port), publisher_(port) {};

    /**
     * \brief Constructor which automatically assigns an ephemeral port to the socket according to the range defined by IANA
     */
    ZMTPSocket() : port_(random(49152, 65535)), publisher_(port_) {};

    bool begin();

    /**
     * \brief Return port used for this listener socket
     * \return Port this socket binds to
     */
    uint16_t getPort() { return port_; }

    ZClient query_clients();

    //  ZMTP 2.0 or 3.0 short frame
    typedef struct {
        byte flags;
        byte size;
        char data [255];
    } zmtp_msg_t;

    // Helper to receive ZMQ messages. First reads the message length and then accordingly many bytes
    static void zmtp_recv(ZClient* client, zmtp_msg_t *msg);
    // Helper to send ZMQ messages
    static void zmtp_send(ZClient* client, zmtp_msg_t *msg);

    // Print bytes from buffer verbatim
    static void print_bytes(int bytes, char* buf);
    // Print content of ZMQ message as bytes verbatim
    static void print_msg(zmtp_msg_t* msg);

private:

    //  ZMTP 3.0 greeting (64 bytes)
    typedef struct {
        byte signature [10];
        byte version [2];
        byte mechanism [20];
        byte as_server [1];
        byte filler [31];
    } zmtp_greeting_t;

    // Server listening to incoming subscriptions
    uint16_t port_;
    ZServer publisher_;
};