#include "Satellite.h"

#define DEBUGLOG_DEFAULT_LOG_LEVEL_TRACE
#include <DebugLog.h>

Satellite::Satellite(const std::string& host_name, NTPClient* ntp_client)
    : cscp_server_(host_name, ntp_client), fsm_(&NEW), chp_heartbeats_(host_name, ntp_client) {

    // Set up transitions:
    fsm_.registerTransition(&NEW, &INIT, (int)Trigger::TRG_INITIALIZE, &on_initialize);
    fsm_.registerTransition(&INIT, &ORBIT, (int)Trigger::TRG_LAUNCH, &on_launch);
    fsm_.registerTransition(&ORBIT, &INIT, (int)Trigger::TRG_LAND, &on_land);
    fsm_.registerTransition(&ORBIT, &ORBIT, (int)Trigger::TRG_RECONFIGURE, &on_reconfigure);
    fsm_.registerTransition(&ORBIT, &RUN, (int)Trigger::TRG_START, &on_start);
    fsm_.registerTransition(&RUN, &ORBIT, (int)Trigger::TRG_STOP, &on_stop);

    // Failure mode transitions:
    fsm_.registerTransition(&ORBIT, &SAFE, (int)Trigger::TRG_INTERRUPT, &on_interrupt);
    fsm_.registerTransition(&RUN, &SAFE, (int)Trigger::TRG_INTERRUPT, &on_interrupt);

    fsm_.registerTransition(&NEW, &ERROR, (int)Trigger::TRG_FAILURE, &on_failure);
    fsm_.registerTransition(&INIT, &ERROR, (int)Trigger::TRG_FAILURE, &on_failure);
    fsm_.registerTransition(&ORBIT, &ERROR, (int)Trigger::TRG_FAILURE, &on_failure);
    fsm_.registerTransition(&RUN, &ERROR, (int)Trigger::TRG_FAILURE, &on_failure);
    fsm_.registerTransition(&SAFE, &ERROR, (int)Trigger::TRG_FAILURE, &on_failure);

    // Recovery transitions - nothing to do from SAFE to INIT
    fsm_.registerTransition(&SAFE, &INIT, (int)Trigger::TRG_RECOVER, NULL);
    // Recovery transitions - same to do as initialization from ERROR to INIT
    fsm_.registerTransition(&ERROR, &INIT, (int)Trigger::TRG_RESET, &on_initialize);

    // Now register our command handler callback with the CSCP server:
    cscp_server_.setCallback(&Satellite::handleCommand, this);

    // Register the state-change handler with the heartbeat generator:
    fsm_.setTransitionCallback(&CHPBeater::send_extrasystole, &chp_heartbeats_);
}

bool Satellite::update() {
    fsm_.update();
    bool retval = cscp_server_.update();
    retval |= chp_heartbeats_.update();
    return retval;
}

std::pair<CSCPServer::MessageType, std::string> Satellite::handleCommand(const std::string& command) {

    // First try commands
    if(command == "get_name") {
        return {CSCPServer::MessageType::SUCCESS, getName()};
    } else if(command == "get_state") {
        return {CSCPServer::MessageType::SUCCESS, getState()};
    } else if(command == "get_status") {
        return {CSCPServer::MessageType::SUCCESS, getStatus()};
    } else if(command == "get_version") {
        return {CSCPServer::MessageType::SUCCESS, getVersion()};
    } else if(command == "get_commands") {
        return {CSCPServer::MessageType::NOTIMPLEMENTED, "Command is not implemented"};
    }

    auto cmd = transitions.find(command);
    // Command not found
    if(cmd == transitions.end()) {
        return {CSCPServer::MessageType::UNKNOWN, "Unknown transition or command"};
    }

    // Trigger transition
    LOG_DEBUG("Triggering transition ", (int)cmd->second);
    if(fsm_.trigger((int)cmd->second)) {
        return {CSCPServer::MessageType::SUCCESS, "Transition successfully initiated"};
    }

    return {CSCPServer::MessageType::INVALID, "Invalid transition for current state"};
}

void Satellite::interrupt() {
    fsm_.trigger((int)Trigger::TRG_INTERRUPT);
}

void Satellite::fail() {
    fsm_.trigger((int)Trigger::TRG_FAILURE);
}

void Satellite::running() {
    LOG_INFO("Running state");
}

void Satellite::on_initialize() {
    LOG_INFO("Initializing");
}
void Satellite::on_launch() {
    LOG_INFO("Launching");
}
void Satellite::on_land() {
    LOG_INFO("Landing");
}
void Satellite::on_reconfigure() {
    LOG_INFO("Reconfiguring");
}
void Satellite::on_start() {
    LOG_INFO("Starting");
}
void Satellite::on_stop() {
    LOG_INFO("Stopping");
}

void Satellite::on_interrupt() {
    LOG_INFO("Interrupting");
}
void Satellite::on_failure() {
    LOG_INFO("Failure");
}
