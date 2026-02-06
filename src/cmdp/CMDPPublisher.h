/**
 * @file
 * @brief MicroSat CMDP Publisher
 *
 * @copyright Copyright (c) 2024-2026 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#pragma once

#include "log.h"
#include "zmtp/AsyncZMTPServer.h"
#include "zmtp/ZMTPFrame.h"
#include "zmtp/ZMTPTypes.h"

#include <map>
#include <string>
#include <vector>

#define CMDP_IDENTIFIER "CMDP\x01"

class CMDPPublisher : public AsyncZMTPServer<ZMTPSocketType::PUB, ZMTPSocketType::SUB> {
    using CMDPClient = AsyncZMTPClient<ZMTPSocketType::PUB, ZMTPSocketType::SUB>;

    /* Subscription management with topic prefix matching */
    struct Subscription {
        std::string prefix;
        CMDPClient* client;
    };

public:
    /**
     * \brief Return singleton instance of the logger
     * \return Logger instance
     */
    static CMDPPublisher& getInstance() { return getInstanceImpl(); }

    /**
     * \brief Initialize the singleton logger instance
     *
     * \param host_name Name of the CMDP host
     */
    static void init(const std::string& host_name);

    /**
     * @brief Start the CMDP publisher
     * @details This method should be called in the setup() function of the main program.
     * @return Boolean indicating the success of the operation
     */
    static bool begin();

    /* Disallow copying, default destructor */
    CMDPPublisher(CMDPPublisher const&) = delete;
    void operator=(CMDPPublisher const&) = delete;
    virtual ~CMDPPublisher() = default;

    /**
     * @brief Get current lowest subscribed log level
     * @details This is used to evaluate the logging macros and abort logging early
     * @return Lowest subscribed log level from CMDP or serial
     */
    static Log::Level getCurrentLevel() {
        return std::min(Log::Level::LOG_LEVEL_SERIAL, getInstance().lowest_subscription_level_);
    }

    /**
     * @brief Get the port this CMDP protocol is communicating over
     * @return Used CMDP port
     */
    static uint16_t getPort();

    /**
     * @brief Send a log message via CMDP to all connected and subscribed peers
     * @details This method takes a string, assembles a full CMDPv1-compliant log message consisting of three frames
     * (topic, header, payload) and sends it to all connected peers which have a corresponding topic subscription.
     *
     * Clients without subscription are skipped, i.e. the messages are not sent over the network.
     *
     * The topic is assembled from the string "LOG/" and the provided log level. The log level should be provided in
     * upper-case characters and shall consist of one of the logging levels defined by the CMDP protocol.
     *
     * The MsgPack library is used to pack the header frame of the CMDP messages.
     *
     * @param level String setting the log level
     * @param file The file name of the file containing the log message
     * @param function The function containing the log message
     * @param line The line number of the log message
     * @param name Name of the logger, added to the topic string
     * @param logmsg Log message to be sent as payload
     */
    void log(const Log::Level level,
             const std::string& file,
             const __FlashStringHelper* function,
             uint32_t line,
             const std::string& name,
             const std::string& logmsg);

    /**
     * @brief Print a log message on the serial interface
     *
     * @param level String setting the log level
     * @param file The file name of the file containing the log message
     * @param function The function containing the log message
     * @param line The line number of the log message
     * @param name Name of the logger, added to the topic string
     * @param logmsg Log message to be sent as payload
     */
    void log_serial(const Log::Level level,
                    const std::string& file,
                    const __FlashStringHelper* function,
                    uint32_t line,
                    const std::string& name,
                    const std::string& logmsg);

protected:
    /* Override to handle subscription frames from SUB clients */
    void onFrameReceived(CMDPClient* client, ZMTPFrame* frame) override;

    /* Override to clear subscriptions for disconnected clients */
    void onClientDisconnected(CMDPClient* client) override;

private:
    /* Obtain the CMDPPublisher instance */
    static CMDPPublisher& getInstanceImpl(const std::string& host_name = "");

    /* Send the notification messages with all log topics - sends currently a static list */
    void send_log_notification(CMDPClient* client);

    /* Update the global logging level from the lowest subscription level we have */
    void update_logging_level();

    /**
     * @brief Constructor for a CMDPv1 publisher
     * @details This class allow to publish CMDPv1 messages and receive topic subscriptions from multiple clients.
     * The TimeLib is used to deduce the local time of sending, if non time is set, the time since start-up of
     * the device will be sent.
     *
     * @param host_name Name of the CMDP host
     */
    CMDPPublisher(const std::string& host_name = "");

    /* Process subscription messages */
    void handle_subscription(CMDPClient* client, bool subscribe, const std::string& topic);

    /* Check if a topic matches a subscription topic prefix */
    bool topic_matches(const std::string& topic, const std::string& subscription_prefix) const;

private:
    /* Subscription list with topic prefix and client */
    std::vector<Subscription> subscriptions_;

    /* Lowest currently active log level */
    Log::Level lowest_subscription_level_ {Log::Level::OFF};

    /* Host name of the CMDP node */
    std::string host_name_;
};
