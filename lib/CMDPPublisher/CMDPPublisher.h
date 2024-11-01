/**
 * @file
 * @brief MicroSat CMDP Publisher
 *
 * @copyright Copyright (c) 2024 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#pragma once

#include "ZMTPSocket.h"

#include <array>
#include <set>
#include <stdint.h>
#include <string>

#define CMDP_IDENTIFIER "CMDP\x01"

// Set default log level for serial logging of not overwritten by build flag
#ifndef LOG_LEVEL_SERIAL
#define LOG_LEVEL_SERIAL DEBUG
#endif

class CMDPPublisher : public ZMTPSocket {
public:
    enum class Level : int {
        TRACE = 0,
        DEBUG = 1,
        INFO = 2,
        WARNING = 3,
        STATUS = 4,
        CRITICAL = 5,
        OFF = 6,
    };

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

    CMDPPublisher(CMDPPublisher const&) = delete;
    void operator=(CMDPPublisher const&) = delete;

    /**
     * \brief Start the CMDP publisher
     * \details This method should be called in the setup() function of the main program.
     * \return Boolean indicating the success of the operation
     */
    static bool begin();

    /**
     * \brief Updating of the CMDP publisher
     * \details This method handles all connections and incoming messages and therefore needs to be called in every
     * iteration of the main program loop() function. It will register new clients and perform the ZMTP 3.0 handshake
     * with them, it will listen to incoming subscription messages from clients and update the subscription database
     * accordingly, and it will close orphaned client connection after disconnect and clear their subscriptions.
     *
     * \return Boolean indicating the success of the operation
     */
    static bool update();

    /**
     * \brief Get the port this CMDP protocol is communicating over
     *
     * \return Used CMDP port
     */
    static uint16_t getPort();

    /**
     * \brief Send a log message via CMDP to all connected and subscribed peers
     * \details This method takes a string, assembles a full CMDPv1-compliant log message consisting of three frames
     * (topic, header, payload) and sends it to all connected peers which have a corresponding topic subscription.
     *
     * Clients without subscription are skipped, i.e. the messages are not sent over the network.
     *
     * The topic is assembled from the string "LOG/" and the provided log level. The log level should be provided in
     * upper-case characters and shall consist of one of the logging levels defined by the CMDP protocol.
     *
     * The MsgPack library is used to pack the header frame of the CMDP messages.
     *
     * \param level String setting the log level
     * \param file The file name of the file containing the log message
     * \param function The function containing the log message
     * \param line The line number of the log message
     * \param name Name of the logger, added to the topic string
     * \param logmsg Log message to be sent as payload
     */
    void log(const Level level,
             const std::string& file,
             const __FlashStringHelper* function,
             uint32_t line,
             const std::string& name,
             const std::string& logmsg);

    /**
     * \brief Send a log message via CMDP to all connected and subscribed peers
     *
     * \param level String setting the log level
     * \param file The file name of the file containing the log message
     * \param function The function containing the log message
     * \param line The line number of the log message
     * \param logmsg Log message to be sent as payload
     */
    void log(const Level level,
             const std::string& file,
             const __FlashStringHelper* function,
             uint32_t line,
             const std::string& logmsg);

    /**
     * \brief Print a log message on the serial interface
     *
     * \param level String setting the log level
     * \param file The file name of the file containing the log message
     * \param function The function containing the log message
     * \param line The line number of the log message
     * \param name Name of the logger, added to the topic string
     * \param logmsg Log message to be sent as payload
     */
    void log_serial(const Level level,
                    const std::string& file,
                    const __FlashStringHelper* function,
                    uint32_t line,
                    const std::string& name,
                    const std::string& logmsg);

    /**
     * \brief Print a log message on the serial interface
     *
     * \param level String setting the log level
     * \param file The file name of the file containing the log message
     * \param function The function containing the log message
     * \param line The line number of the log message
     * \param logmsg Log message to be sent as payload
     */
    void log_serial(const Level level,
                    const std::string& file,
                    const __FlashStringHelper* function,
                    uint32_t line,
                    const std::string& logmsg);

    static Level getCurrentLevel() { return std::min(Level::LOG_LEVEL_SERIAL, getInstance().lowest_subscription_level_); }

private:
    static CMDPPublisher& getInstanceImpl(const std::string& host_name = "");

    /**
     * \brief Constructor for a CMDPv1 publisher
     * \details This class allow to publish CMDPv1 messages and receive topic subscriptions from multiple clients.
     * The TimeLib is used to deduce the local time of sending, if non time is set, the time since start-up of
     * the device will be sent.
     *
     * \param host_name Name of the CMDP host
     */
    CMDPPublisher(const std::string& host_name = "");

    // Register new clients and perform handshake
    void handle_connect();
    // Handle all incoming messages from clients (subscriptions, unsubscription, ...)
    void handle_messages();
    // Clean up after client disconnect, clear subscriptions
    void handle_disconnect();

    // Update the global logging level from the lowest subscription level we have
    void update_logging_level();

    std::string get_level_identifier(const Level lvl);

    // Host name of this CMDP publisher
    std::string host_name_ {};

    // List of clients for opened connections
    std::array<ZClient, 8> clients_;
    std::array<bool, 8> clients_active_;
    std::array<std::set<std::string>, 8> subscriptions_;
    Level lowest_subscription_level_ {Level::OFF};
};

#ifndef __FILE_NAME__
/**
 *  @brief Base name of the file without the directory
 */
#define __FILE_NAME__ (strrchr(__FILE__, '/') ? strrchr(__FILE__, '/') + 1 : __FILE__)
#endif

#define LOG(level, ...)                                                                                                     \
    if(CMDPPublisher::Level::level >= CMDPPublisher::getCurrentLevel())                                                     \
    CMDPPublisher::getInstance().log(CMDPPublisher::Level::level, __FILE_NAME__, FPSTR(__func__), __LINE__, __VA_ARGS__)

#define LOGS(level, ...)                                                                                                    \
    if(CMDPPublisher::Level::level >= CMDPPublisher::Level::LOG_LEVEL_SERIAL)                                               \
    CMDPPublisher::getInstance().log_serial(                                                                                \
        CMDPPublisher::Level::level, __FILE_NAME__, FPSTR(__func__), __LINE__, __VA_ARGS__)

// Some comment on __func__: this resides on flash storage, so we need to access it using FPSTR(). Copying it to string is
// cumbersome, so passing through the pointer and creating the final object directly from the __FlashStringHelper pointer.
