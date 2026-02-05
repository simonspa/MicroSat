/**
 * @file
 * @brief MicroSat logging macros
 *
 * @copyright Copyright (c) 2026 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#include "log.h"
#include "cmdp/CMDPPublisher.h"

std::string Log::getLevelIdentifier(const Log::Level lvl) {

    switch(lvl) {
    case Level::TRACE: return "TRACE";
    case Level::DEBUG: return "DEBUG";
    case Level::INFO: return "INFO";
    case Level::WARNING: return "WARNING";
    case Level::STATUS: return "STATUS";
    case Level::CRITICAL: return "CRITICAL";
    default: return "OFF";
    }
}

Log::Level Log::getCurrentLevel() {
    return CMDPPublisher::getCurrentLevel();
}

void Log::log(const Log::Level level,
              const std::string& file,
              const __FlashStringHelper* function,
              uint32_t line,
              const std::string& name,
              const std::string& logmsg) {

    CMDPPublisher::getInstance().log(level, file, function, line, name, logmsg);
}

void Log::log(const Log::Level level,
              const std::string& file,
              const __FlashStringHelper* function,
              uint32_t line,
              const std::string& logmsg) {

    CMDPPublisher::getInstance().log(level, file, function, line, "MICROSAT", logmsg);
}

void Log::log_serial(const Log::Level level,
                     const std::string& file,
                     const __FlashStringHelper* function,
                     uint32_t line,
                     const std::string& name,
                     const std::string& logmsg) {

    CMDPPublisher::getInstance().log_serial(level, file, function, line, name, logmsg);
}

void Log::log_serial(const Log::Level level,
                     const std::string& file,
                     const __FlashStringHelper* function,
                     uint32_t line,
                     const std::string& logmsg) {

    CMDPPublisher::getInstance().log_serial(level, file, function, line, "MICROSAT", logmsg);
}
