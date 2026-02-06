/**
 * @file
 * @brief MicroSat Base Satellite implementation
 *
 * @copyright Copyright (c) 2024 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#include "BaseSatellite.h"
#include "cmdp/CMDPPublisher.h"
#include "log.h"

#include <TimeLib.h>

#include <functional>

BaseSatellite::BaseSatellite(const std::string& group_name, const std::string& host_name)
    : canonical_name_("MicroSat." + host_name), chirper_(group_name, canonical_name_), cscp_server_(canonical_name_),
      fsm_(&NEW), chp_heartbeats_(canonical_name_),
      chp_listener_(std::bind(&BaseSatellite::interrupt, this, std::placeholders::_1)), time_client_(ntp_udp_) {

    // Prepare one server listening to incoming subscriptions
    CMDPPublisher::init(canonical_name_);

    // Set up transitions:
    fsm_.registerTransition(&NEW, &INIT, (int)Trigger::TRG_INITIALIZE, &BaseSatellite::on_initialize, this);
    fsm_.registerTransition(&INIT, &ORBIT, (int)Trigger::TRG_LAUNCH, &BaseSatellite::on_launch, this);
    fsm_.registerTransition(&ORBIT, &INIT, (int)Trigger::TRG_LAND, &BaseSatellite::on_land, this);
    fsm_.registerTransition(&ORBIT, &RUN, (int)Trigger::TRG_START, &BaseSatellite::on_start, this);
    fsm_.registerTransition(&RUN, &ORBIT, (int)Trigger::TRG_STOP, &BaseSatellite::on_stop, this);

    // Failure mode transitions:
    fsm_.registerTransition(&ORBIT, &SAFE, (int)Trigger::TRG_INTERRUPT, &BaseSatellite::on_interrupt, this);
    fsm_.registerTransition(&RUN, &SAFE, (int)Trigger::TRG_INTERRUPT, &BaseSatellite::on_interrupt, this);

    fsm_.registerTransition(&NEW, &ERROR, (int)Trigger::TRG_FAILURE, &BaseSatellite::on_failure, this);
    fsm_.registerTransition(&INIT, &ERROR, (int)Trigger::TRG_FAILURE, &BaseSatellite::on_failure, this);
    fsm_.registerTransition(&ORBIT, &ERROR, (int)Trigger::TRG_FAILURE, &BaseSatellite::on_failure, this);
    fsm_.registerTransition(&RUN, &ERROR, (int)Trigger::TRG_FAILURE, &BaseSatellite::on_failure, this);
    fsm_.registerTransition(&SAFE, &ERROR, (int)Trigger::TRG_FAILURE, &BaseSatellite::on_failure, this);

    // Recovery transitions - nothing to do from SAFE to INIT
    fsm_.registerTransition(&SAFE, &INIT, (int)Trigger::TRG_RECOVER);
    fsm_.registerTransition(&SAFE, &INIT, (int)Trigger::TRG_INITIALIZE, &BaseSatellite::on_initialize, this);
    // Recovery transitions - same to do as initialization from ERROR to INIT
    fsm_.registerTransition(&ERROR, &INIT, (int)Trigger::TRG_RESET, &BaseSatellite::on_initialize, this);
    fsm_.registerTransition(&ERROR, &INIT, (int)Trigger::TRG_INITIALIZE, &BaseSatellite::on_initialize, this);

    // Now register our command handler callback with the CSCP server:
    cscp_server_.setCallback(&BaseSatellite::handleCommand, this);

    // Register the state-change handler with the heartbeat generator:
    fsm_.setTransitionCallback(&CHPBeater::send_extrasystole, &chp_heartbeats_);
}

std::string BaseSatellite::getVersion() const {
    return std::string(MICROSAT_VERSION);
}

void BaseSatellite::enable_reconfiguration() {
    fsm_.registerTransition(&ORBIT, &ORBIT, (int)Trigger::TRG_RECONFIGURE, &BaseSatellite::on_reconfigure, this);
    can_reconfigure_ = true;
}

std::function<void(bool, IPAddress, uint16_t)> BaseSatellite::getHeartbeatCallback() {
    return std::bind(&CHPStethoscope::handle_subscriptions,
                     &chp_listener_,
                     std::placeholders::_1,
                     std::placeholders::_2,
                     std::placeholders::_3);
}

void BaseSatellite::begin() {
    // Start NTP client
    time_client_.begin();
    time_client_.update();
    setTime(time_client_.getEpochTime());

    // Start the CHIRP manager:
    chirper_.begin();

    // Register services - this also sends the OFFER CHIRP beacons
    chirper_.RegisterService(CHIRPManager::ServiceIdentifier::MONITORING, CMDPPublisher::getPort());
    chirper_.RegisterService(CHIRPManager::ServiceIdentifier::CONTROL, this->getCommandPort());
    chirper_.RegisterService(CHIRPManager::ServiceIdentifier::HEARTBEAT, this->getHeartbeatPort());
    chirper_.RegisterCallback(CHIRPManager::ServiceIdentifier::HEARTBEAT, this->getHeartbeatCallback());

    // Start the log publisher
    CMDPPublisher::begin();

    LOG(STATUS, "MicroSat " + getVersion());

    // Start listening for commands
    cscp_server_.begin();
    // Start sending heartbeats
    chp_heartbeats_.begin();

    LOG(STATUS, "Starting satellite " + getName());
}

bool BaseSatellite::update() {
    // Update local time
    time_client_.update();
    setTime(time_client_.getEpochTime());

    // Check if we need to send a heartbeat out
    bool retval = chp_heartbeats_.update();
    // Process incoming heartbeats
    retval |= chp_listener_.update();

    // Update the FSM state, i.e. execute the on_state method
    fsm_.update();

    return retval;
}

std::tuple<CSCPServer::MessageType, std::string, std::optional<CSCPServer::Payload>>
BaseSatellite::handleCommand(const std::string& command, const CSCPServer::Payload& payload) {

    LOG(DEBUG, "CTRL", "Processing transition or command " + command);

    // First try commands
    if(command == "get_name") {
        return {CSCPServer::MessageType::SUCCESS, getName(), {}};
    } else if(command == "get_state") {
        Value value;
        if(toValue(getStateCode(), value)) {
            return {CSCPServer::MessageType::SUCCESS, getState(), value};
        } else {
            return {CSCPServer::MessageType::SUCCESS, getState(), {}};
        }
    } else if(command == "get_status") {
        return {CSCPServer::MessageType::SUCCESS, getStatus(), {}};
    } else if(command == "get_version") {
        return {CSCPServer::MessageType::SUCCESS, getVersion(), {}};
    } else if(command == "get_commands") {
        Dictionary command_dict;
        command_dict["initialize"] = "Initialize satellite (payload: config as flat MessagePack dict with strings as keys)";
        command_dict["launch"] = "Launch satellite";
        command_dict["land"] = "Land satellite";
        if(can_reconfigure_) {
            command_dict["reconfigure"] =
                "Reconfigure satellite (payload: partial config as flat MessagePack dict with strings as keys)";
        }
        command_dict["start"] = "Start new run (payload: run number as MessagePack integer)";
        command_dict["stop"] = "Stop run";

        // Get commands
        command_dict["get_name"] = "Get canonical name of satellite";
        command_dict["get_version"] = "Get Constellation version of satellite";
        command_dict["get_commands"] =
            "Get commands supported by satellite (returned in payload as flat MessagePack dict with strings as keys)";
        command_dict["get_state"] = "Get state of satellite";
        command_dict["get_status"] = "Get status of satellite";
        command_dict["get_config"] =
            "Get config of satellite (returned in payload as flat MessagePack dict with strings as keys)";
        command_dict["get_run_id"] = "Current or last run identifier";
        return {CSCPServer::MessageType::SUCCESS,
                std::to_string(command_dict.size()) + " commands known, list attached in payload",
                std::move(command_dict)};
    } else if(command == "get_config") {
        auto dict = config_.getDictionary();
        return {CSCPServer::MessageType::SUCCESS,
                std::to_string(dict.size()) + " configuration keys, dictionary attached in payload",
                std::move(dict)};
    } else if(command == "get_run_id") {
        return {CSCPServer::MessageType::SUCCESS, run_identifier_, {}};
    }

    auto cmd = transitions.find(command);
    // Command not found
    if(cmd == transitions.end()) {
        LOG(WARNING, "CTRL", "Unknown transition or command " + command);
        return {CSCPServer::MessageType::UNKNOWN, "Unknown transition or command", {}};
    }

    if(!can_reconfigure_ && cmd->second == Trigger::TRG_RECONFIGURE) {
        LOG(INFO, "CTRL", "Satellite does not support reconfiguration");
        return {CSCPServer::MessageType::NOTIMPLEMENTED, "Transition reconfigure is not implemented by this satellite", {}};
    }

    // Trigger transition
    LOG(DEBUG, "CSCP", "Triggering transition " + std::to_string((int)cmd->second));
    if(fsm_.trigger((int)cmd->second, payload)) {
        return {CSCPServer::MessageType::SUCCESS, "Transition successfully initiated", {}};
    }

    return {CSCPServer::MessageType::INVALID, "Invalid transition for current state", {}};
}

void BaseSatellite::interrupt(const std::string& status) {
    if(fsm_.trigger((int)Trigger::TRG_INTERRUPT)) {
        setStatus(status);
        LOG(WARNING, "CTRL", "Interrupting operation: " + status);
    }
}

void BaseSatellite::fail(const std::string& status) {
    if(fsm_.trigger((int)Trigger::TRG_FAILURE)) {
        setStatus(status);
        LOG(CRITICAL, "CTRL", "Critical failure: " + status);
    }
}

bool BaseSatellite::on_initialize(const CSCPServer::Payload& payload) {
    if(!std::holds_alternative<Dictionary>(payload)) {
        return false;
    }
    config_ = Configuration(std::get<Dictionary>(payload));

    // Read own settings:
    chp_heartbeats_.setMaxHeartbeatInterval(config_.get<long unsigned int>("_max_heartbeat_interval", CHP_MAX_INTERVAL));

    initializing(config_);
    return true;
}

bool BaseSatellite::on_launch(const CSCPServer::Payload&) {
    launching();
    return true;
}

bool BaseSatellite::on_land(const CSCPServer::Payload&) {
    landing();
    return true;
}

bool BaseSatellite::on_reconfigure(const CSCPServer::Payload& payload) {
    if(!std::holds_alternative<Dictionary>(payload)) {
        return false;
    }
    // FIXME we should not just overwrite here!
    config_ = Configuration(std::get<Dictionary>(payload));
    reconfiguring(config_);
    return true;
}

bool BaseSatellite::on_start(const CSCPServer::Payload& payload) {
    if(!std::holds_alternative<std::string>(payload)) {
        return false;
    }
    run_identifier_ = std::get<std::string>(payload);
    starting(run_identifier_);
    return true;
}

bool BaseSatellite::on_stop(const CSCPServer::Payload&) {
    stopping();
    return true;
}

bool BaseSatellite::on_interrupt(const CSCPServer::Payload&) {
    interrupting();
    return true;
}
bool BaseSatellite::on_failure(const CSCPServer::Payload&) {
    failing();
    return true;
}
