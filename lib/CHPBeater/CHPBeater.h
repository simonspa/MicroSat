#pragma once

#include "ZMTPSocket.h"

#include <array>
#include <set>
#include <stdint.h>
#include <string>

#include <NTPClient.h>

#define CHP_IDENTIFIER "CHP\x01"

class CHPBeater : public ZMTPSocket {
public:
    /**
     * \brief Constructor for a CHP Server (PUB socket)
     *
     * \param host_name Name of the CHP host
     * \param ntp_client Optional pointer to a NTPClient to allow sending the local time.
     */
    CHPBeater(const std::string& host_name = "", NTPClient* ntp_client = nullptr);

    /**
     * \brief Updating of the CHP publisher
     * \details This method handles all connections and incoming messages and therefore needs to be called in every
     * iteration of the main program loop() function. It will register new clients and perform the ZMTP 3.0 handshake
     * with them, it will listen to incoming subscription messages from clients and update the subscription database
     * accordingly, and it will close orphaned client connection after disconnect and clear their subscriptions.
     *
     * \return Boolean indicating the success of the operation
     */
    bool update();

    bool begin() { return ZMTPSocket::begin(); }

    std::string getHostname() const { return host_name_; }

    void send_extrasystole(uint8_t state_code);

private:
    // Register new clients and perform handshake
    void handle_connect();
    // Handle all incoming request messages from clients
    void handle_messages();
    // Clean up after client disconnect
    void handle_disconnect();

    void send_heartbeat();

    // Host name of this CHP publisher
    std::string host_name_ {};

    // Keep last state we had seen from FSM
    uint8_t current_state_code_ {};

    // Keep track of heartbeats:
    long unsigned int last_heartbeat_sent_ {millis()};
    long unsigned int heartbeat_period_ {10000};

    // List of clients for opened connections
    std::array<ZClient, 16> clients_;
    std::array<bool, 16> clients_active_;

    // NTP Client pointer
    NTPClient* time_client_;
};
