/**
 * @file
 * @brief MicroSat Satellite implementation
 *
 * @copyright Copyright (c) 2024 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#include "Satellite.h"
#include "cmdp/CMDPPublisher.h"
#include "log.h"

#include <TimeLib.h>

#include <functional>

Satellite::Satellite(const std::string& group_name, const std::string& host_name) : BaseSatellite(group_name, host_name) {}

void Satellite::running() {}

void Satellite::initializing(Configuration& config) {
    LOG(INFO, "Calling `initializing` satellite function");
}

void Satellite::launching() {
    LOG(INFO, "Calling `launching` satellite function");
}

void Satellite::landing() {
    LOG(INFO, "Calling `landing` satellite function");
}

void Satellite::reconfiguring(const Configuration& config) {
    LOG(INFO, "Calling `reconfiguring` satellite function");
}

void Satellite::starting(const std::string& run_identifier) {
    LOG(INFO, "Calling `starting` satellite function");
}

void Satellite::stopping() {
    LOG(INFO, "Calling `stopping` satellite function");
}

void Satellite::interrupting() {
    LOG(INFO, "Calling `interrupting` satellite function");
}

void Satellite::failing() {
    LOG(INFO, "Calling `failing` satellite function");
}
