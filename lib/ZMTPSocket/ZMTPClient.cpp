/**
 * @file
 * @brief MicroSat ZMTP Client implementation
 *
 * @copyright Copyright (c) 2024 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#include "ZMTPClient.h"

ZMTPClient::ZMTPClient(const ZClient& other) : ZClient(other), active_(true) {
    endpoint_ = std::string(remoteIP().toString().c_str()) + ":" + std::to_string(remotePort());

    // Name defaults to endpoint until it is set explicitly:
    name_ = endpoint_;
}

int ZMTPClient::connect(IPAddress ip, uint16_t port) {
    endpoint_ = std::string(ip.toString().c_str()) + ":" + std::to_string(port);
    active_ = true;
    return ZClient::connect(ip, port);
}

bool ZMTPClient::disconnected() {
    // Unfortunately they seem to just vanish without requiring an explicit stopping. So we need another means to detect if
    // need to trigger log level recalculation - using an explicit active flag to keep track of previous state and compare to
    // connection status
    return active_ && !connected();
}

bool ZMTPClient::active() const {
    return active_;
}

bool ZMTPClient::hasName() const {
    return has_name_;
}
void ZMTPClient::setName(const std::string& name) {
    name_ = name;
    has_name_ = true;
}
const std::string& ZMTPClient::getName() const {
    return name_;
}
const std::string& ZMTPClient::getEndpoint() const {
    return endpoint_;
}
