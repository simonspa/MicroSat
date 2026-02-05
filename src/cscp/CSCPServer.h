/**
 * @file
 * @brief MicroSat CSCP Server
 *
 * @copyright Copyright (c) 2024 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#pragma once

#include "config/Configuration.h"
#include "log.h"
#include "zmtp/AsyncZMTPServer.h"
#include "zmtp/ZMTPFrame.h"
#include "zmtp/ZMTPTypes.h"

#include <array>
#include <optional>
#include <set>
#include <stdint.h>
#include <string>

#define CSCP_IDENTIFIER "CSCP\x01"

class CSCPServer : public AsyncZMTPServer<ZMTPSocketType::REP, ZMTPSocketType::REQ> {
    using CSCPClient = AsyncZMTPClient<ZMTPSocketType::REP, ZMTPSocketType::REQ>;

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

    std::string getCanonicalName() const { return canonical_name_; }

private:
    /**
     * @brief Callback for new clients that connected
     * @details This callback can be overridden by concrete server implementations to process new clients connecting
     *
     * @param client The newly connected client
     */
    void onClientConnected(CSCPClient* client) override;

    /**
     * @brief Callback for clients that disconnect
     * @details This callback can be overridden by concrete server implementations to process clients disconnecting.
     *
     * @param client The client disconnecting
     */
    void onClientDisconnected(CSCPClient* client) override;

    /**
     * @brief Callback for the reception of multi-frame messages
     * @details This callback can be overridden by server implementations to receive data in full multi-frame messages.
     *
     * @param client Client this message was received from
     * @param frames Vector of ZMTP frames forming a full message
     */
    void onMessageReceived(CSCPClient* client, std::vector<ZMTPFrame>& frames) override;

    // reply to command
    void
    send_reply(CSCPClient* client, MessageType type, const std::string& reply, const std::optional<Payload>& payload = {});

    // Host name of this node
    std::string canonical_name_ {};

    // Callback for incoming command messages
    std::function<Reply(const std::string& cmd, const Payload& payload)> callback_;
};
