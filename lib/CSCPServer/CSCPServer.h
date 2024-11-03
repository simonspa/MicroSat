/**
 * @file
 * @brief MicroSat CSCP Server
 *
 * @copyright Copyright (c) 2024 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#pragma once

#include <Configuration.h>
#include "ZMTPSocket.h"

#include <array>
#include <optional>
#include <set>
#include <stdint.h>
#include <string>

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
        /** Ill-formed communication */
        ERROR = '\x06',
    };

    using Payload = std::variant<std::monostate, Dictionary, List, Value, std::string>;
    using Reply = std::tuple<MessageType, std::string, std::optional<Payload>>;

    /**
     * \brief Constructor for a CSCP Server (REP socket)
     *
     * \param host_name Name of the CSCP host
     */
    CSCPServer(const std::string& host_name = "");

    template <typename fct, typename obj> void setCallback(fct function_pointer, obj object_pointer) {
        callback_ = std::bind(function_pointer, object_pointer, std::placeholders::_1, std::placeholders::_2);
    }

    /**
     * \brief Updating of the CSCP server
     * \details This method handles all connections and incoming messages and therefore needs to be called in every
     * iteration of the main program loop() function. It will register new clients and perform the ZMTP 3.0 handshake
     * with them, it will listen to incoming request messages from clients and send replies.
     *
     * \return Boolean indicating the success of the operation
     */
    bool update();

    /**
     * \brief Start the CSCP server
     * \return Boolean indicating the success of the operation
     */
    bool begin() { return ZMTPSocket::begin(); }

    std::string getHostname() const { return host_name_; }

private:
    // Register new clients and perform handshake
    void handle_connect();
    // Handle all incoming request messages from clients
    bool handle_messages();
    // Clean up after client disconnect
    void handle_disconnect();

    // reply to command
    void send_reply(ZMTPClient* client, MessageType type, std::string reply, std::optional<Payload> payload = {});

    // Host name of this CMDP publisher
    std::string host_name_ {};

    // Callback for incoming command messages
    std::function<Reply(const std::string& cmd, const Payload& payload)> callback_;

    // List of clients for opened connections
    std::array<ZMTPClient, 8> clients_;
    std::array<bool, 8> clients_active_;
};
