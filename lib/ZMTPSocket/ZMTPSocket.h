/**
 * @file
 * @brief Minimalist ZMTP Socket implementation, lacking many ZMQ features
 *
 * @copyright Copyright (c) 2024 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#pragma once

#include <string>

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

class ZMTPClient : public ZClient {
public:
    ZMTPClient() = default;
    ZMTPClient(const ZClient& other);

    int connect(IPAddress ip, uint16_t port) override;

    /**
     * \brief Helper to check if this client used to be active but has disconnected meanwhile
     * \details Unfortunately clients seem to vanish without requiring an explicit stopping. This means we need another way
     *          to detect if the client has actively disconnected. We use an explicit active flag to keep track of its
     *          previous state and compare it to the current connection status
     * \return True if this client has disconnected
     */
    bool disconnected();

    bool hasName() const;
    void setName(const std::string& name);
    const std::string& getName() const;
    const std::string& getEndpoint() const;

private:
    bool active_ {false};
    std::string name_ {};
    bool has_name_ {false};
    std::string endpoint_ {};
};

class ZMTPSocket {
public:
    enum class Type {
        PUB,
        SUB,
        REQ,
        REP
    };

    /**
     * \brief Return port used for this listener socket
     * \return Port this socket binds to
     */
    uint16_t getPort() { return port_; }

protected:
    /**
     * \brief Constructor which takes a defined port to listen for messages on
     *
     * \param port Port to listen on for incoming ZMTP3 messages
     */
    explicit ZMTPSocket(Type incoming, Type outgoing, uint16_t port)
        : socket_in_(incoming), socket_out_(outgoing), port_(port), publisher_(port) {};

    /**
     * \brief Constructor which automatically assigns an ephemeral port to the socket according to the range defined by IANA
     */
    ZMTPSocket(Type incoming, Type outgoing)
        : socket_in_(incoming), socket_out_(outgoing), port_(random(49152, 65535)), publisher_(port_) {};

    bool begin();

    ZMTPClient query_clients();

    bool perform_handshake(ZMTPClient* client);

    //  ZMTP 2.0 or 3.0 short frame
    // Flags are: SNDMORE (bit 0), LONG (bit 1) and COMMAND (bit 2), the rest must be zero
    typedef struct {
        byte flags;
        byte size;
        char data[255];
    } zmtp_msg_t;

    // Helper to receive ZMQ messages. First reads the message length and then accordingly many bytes
    static void zmtp_recv(ZMTPClient* client, zmtp_msg_t* msg);
    // Helper to send ZMQ messages
    static void zmtp_send(ZMTPClient* client, zmtp_msg_t* msg);

    // Print bytes from buffer verbatim
    static void print_bytes(int bytes, char* buf);
    // Print content of ZMQ message as bytes verbatim
    static void print_msg(zmtp_msg_t* msg);

private:
    //  ZMTP 3.0 greeting (64 bytes)
    typedef struct {
        byte signature[10];
        byte version[2];
        byte mechanism[20];
        byte as_server[1];
        byte filler[31];
    } zmtp_greeting_t;

    /**
     * \brief Helper to inject correct socket type identifier into handshake data
     * \param data Pointer to handshake data
     */
    void append_outgoing_socket_type(void* data);

    /**
     * \brief Helper to verify correct socket type identifier in received handshake data
     * \param data Pointer to received handshake data
     * \param length Number of characters available for comparison
     */
    bool verify_incoming_socket_type(char* data, size_t length);

    // Types of ports:
    Type socket_in_;
    Type socket_out_;

    // Server listening to incoming subscriptions
    uint16_t port_;
    ZServer publisher_;
};
