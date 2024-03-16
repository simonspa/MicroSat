#include "Satellite.h"

#define DEBUGLOG_DEFAULT_LOG_LEVEL_TRACE
#include <DebugLog.h>

std::map<std::string, Satellite::Trigger> Satellite::transitions {
    {"initialize", Satellite::Trigger::INITIALIZE},
    {"launch",     Satellite::Trigger::LAUNCH    },
    {"land",       Satellite::Trigger::LAND      },
    {"start",      Satellite::Trigger::START     },
    {"stop",       Satellite::Trigger::STOP      },
    {"recover",    Satellite::Trigger::RECOVER   },
    {"reset",      Satellite::Trigger::RESET     },
};

Satellite::Satellite(const std::string& host_name, NTPClient* ntp_client) : cscp_server_(host_name, ntp_client), fsm_(&NEW) {
    // Set up transitions:
    fsm_.registerTransition(&NEW, &INIT, (int)Trigger::INITIALIZE, &on_initialize);
    fsm_.registerTransition(&INIT, &ORBIT, (int)Trigger::LAUNCH, &on_launch);
    fsm_.registerTransition(&ORBIT, &INIT, (int)Trigger::LAND, &on_land);
    fsm_.registerTransition(&ORBIT, &RUN, (int)Trigger::START, &on_start);
    fsm_.registerTransition(&RUN, &ORBIT, (int)Trigger::STOP, &on_stop);

    // Failure mode transitions:
    fsm_.registerTransition(&ORBIT, &SAFE, (int)Trigger::INTERRUPT, &on_interrupt);
    fsm_.registerTransition(&RUN, &SAFE, (int)Trigger::INTERRUPT, &on_interrupt);

    fsm_.registerTransition(&NEW, &ERROR, (int)Trigger::FAILURE, &on_failure);
    fsm_.registerTransition(&INIT, &ERROR, (int)Trigger::FAILURE, &on_failure);
    fsm_.registerTransition(&ORBIT, &ERROR, (int)Trigger::FAILURE, &on_failure);
    fsm_.registerTransition(&RUN, &ERROR, (int)Trigger::FAILURE, &on_failure);
    fsm_.registerTransition(&SAFE, &ERROR, (int)Trigger::FAILURE, &on_failure);

    // Recovery transitions - nothing to do from SAFE to INIT
    fsm_.registerTransition(&SAFE, &INIT, (int)Trigger::RECOVER, NULL);
    // Recovery transitions - same to do as initialization from ERROR to INIT
    fsm_.registerTransition(&ERROR, &INIT, (int)Trigger::RESET, &on_initialize);

    // Now register our command handler callback with the CSCP server:
    cscp_server_.setCallback(&Satellite::handleCommand, this);
}

std::pair<CSCPServer::MessageType, std::string> Satellite::handleCommand(const std::string& command) {

    auto cmd = transitions.find(command);
    // Command not found
    if(cmd == transitions.end()) {
        return {CSCPServer::MessageType::UNKNOWN, "Unknown transition or command"};
    }
    // FIXME log here

    // Trigger transition
    LOG_DEBUG("Triggering transition ", (int)cmd->second);
    if(!fsm_.trigger((int)cmd->second)) {
        return {CSCPServer::MessageType::INVALID, "Invalid transition for current state"};
    }

    return {CSCPServer::MessageType::SUCCESS, "."};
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
