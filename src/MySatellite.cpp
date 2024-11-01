/**
 * @file
 * @brief MicroSat Example Satellite implementation
 *
 * @copyright Copyright (c) 2024 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#include "MySatellite.h"
#include "CMDPPublisher.h"

MySatellite::MySatellite(const std::string& host_name) : Satellite(host_name) {};

void MySatellite::initializing(const Configuration& config) {
    LOG(INFO, "SATELLITE", "Houston, this is MySatellite initializing");

    if(config.has("key")) {
        LOG(INFO, "SATELLITE", "key = " + config.getText("key", ""));
    }
}

void MySatellite::launching() {
    LOG(INFO, "SATELLITE", "Houston, this is MySatellite launching");
}

void MySatellite::landing() {
    LOG(INFO, "SATELLITE", "Houston, this is MySatellite landing");
}

void MySatellite::reconfiguring(const Configuration& config) {
    LOG(INFO, "SATELLITE", "Houston, this is MySatellite reconfiguring");
}

void MySatellite::starting(const std::string& run_identifier) {
    LOG(INFO, "SATELLITE", "Houston, this is MySatellite starting run " + run_identifier);
}

void MySatellite::stopping() {
    LOG(INFO, "SATELLITE", "Houston, this is MySatellite stopping");
}

void MySatellite::interrupting() {
    LOG(WARNING, "SATELLITE", "Houston, you have a problem, going into SAFE mode");
}

void MySatellite::failing() {
    LOG(CRITICAL, "SATELLITE", "Houston, we have a problem, going into ERROR state");
}
