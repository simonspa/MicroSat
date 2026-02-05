/**
 * @file
 * @brief MicroSat logging macros
 *
 * @copyright Copyright (c) 2024-2026 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#pragma once

#include <stdint.h>
#include <string>
#include <WString.h>

// Set default log level for serial logging of not overwritten by build flag
#ifndef LOG_LEVEL_SERIAL
#define LOG_LEVEL_SERIAL TRACE
#endif

namespace Log {

    enum class Level : int {
        TRACE = 0,
        DEBUG = 1,
        INFO = 2,
        WARNING = 3,
        STATUS = 4,
        CRITICAL = 5,
        OFF = 6,
    };

    std::string getLevelIdentifier(const Level lvl);

    Level getCurrentLevel();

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

} // namespace Log

#ifndef __FILE_NAME__
/**
 *  @brief Base name of the file without the directory
 */
#define __FILE_NAME__ (strrchr(__FILE__, '/') ? strrchr(__FILE__, '/') + 1 : __FILE__)
#endif

#define LOG(level, ...)                                                                                                     \
    if(Log::Level::level >= Log::getCurrentLevel())                                                                         \
    Log::log(Log::Level::level, __FILE_NAME__, FPSTR(__func__), __LINE__, __VA_ARGS__)

#define LOGS(level, ...)                                                                                                    \
    if(Log::Level::level >= Log::Level::LOG_LEVEL_SERIAL)                                                                   \
    Log::log_serial(Log::Level::level, __FILE_NAME__, FPSTR(__func__), __LINE__, __VA_ARGS__)

// Some comment on __func__: this resides on flash storage, so we need to access it using FPSTR(). Copying it to string is
// cumbersome, so passing through the pointer and creating the final object directly from the __FlashStringHelper pointer.
