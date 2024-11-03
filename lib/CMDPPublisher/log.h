/**
 * @file
 * @brief MicroSat logging macros
 *
 * @copyright Copyright (c) 2024 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#pragma once

#include "CMDPPublisher.h"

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
