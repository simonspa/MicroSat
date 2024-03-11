#pragma once

#include "ZMTPSocket.h"

#include <array>
#include <set>
#include <stdint.h>
#include <string>

#include <NTPClient.h>

#define CSCP_IDENTIFIER "CSCP\x01"

class CSCPServer : public ZMTPSocket {
    public:
        /** Enum describing the type of CSCP1 message */
        enum class MessageType : std::uint8_t {
            /** Request with a command */
            REQUEST = '\x00',
            /** Command is being executed */
            SUCCESS = '\x01',
            /** Command is valid but not implemented */
            NOTIMPLEMENTED = '\x02',
            /** Command is valid but mandatory payload information is missing or incorrectly formatted */
            INCOMPLETE = '\x03',
            /** Command is invalid for the current state */
            INVALID = '\x04',
            /** Command is entirely unknown */
            UNKNOWN = '\x05',
        };

        /**
         * \brief Constructor for a CSCP Server (REP socket)
         *
         * \param host_name Name of the CSCP host
         * \param ntp_client Optional pointer to a NTPClient to allow sending the local time.
         */
        CSCPServer(const std::string& host_name = "", NTPClient* ntp_client = nullptr);

        /**
         * \brief Updating of the CSCP server
         * \details This method handles all connections and incoming messages and therefore needs to be called in every
         * iteration of the main program loop() function. It will register new clients and perform the ZMTP 3.0 handshake
         * with them, it will listen to incoming request messages from clients and send replies.
         *
         * \return Boolean indicating the success of the operation
         */
        bool update();

        bool begin() { return ZMTPSocket::begin(); }

    private:
        // Register new clients and perform handshake
        void handle_connect();
        // Handle all incoming request messages from clients
        void handle_messages();
        // Clean up after client disconnect
        void handle_disconnect();

        // reply to command
        void send_reply(ZClient *client, MessageType type, std::string reply);

        // Host name of this CMDP publisher
        std::string host_name_{};

        // List of clients for opened connections
        std::array<ZClient, 8> clients_;
        std::array<bool, 8> clients_active_;

        // NTP Client pointer
        NTPClient* time_client_;
};

