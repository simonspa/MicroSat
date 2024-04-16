#include "Satellite.h"
#include "CMDPPublisher.h"

#define DEBUGLOG_DEFAULT_LOG_LEVEL_DEBUG
#include <DebugLog.h>
#include <functional>

Satellite::Satellite(const std::string& host_name)
    : cscp_server_(host_name), fsm_(&NEW), chp_heartbeats_(host_name),
      chp_listener_(std::bind(&Satellite::interrupt, this, std::placeholders::_1)) {

    // Set up transitions:
    fsm_.registerTransition(&NEW, &INIT, (int)Trigger::TRG_INITIALIZE, &Satellite::on_initialize, this);
    fsm_.registerTransition(&INIT, &ORBIT, (int)Trigger::TRG_LAUNCH, &Satellite::on_launch, this);
    fsm_.registerTransition(&ORBIT, &INIT, (int)Trigger::TRG_LAND, &Satellite::on_land, this);
    fsm_.registerTransition(&ORBIT, &RUN, (int)Trigger::TRG_START, &Satellite::on_start, this);
    fsm_.registerTransition(&RUN, &ORBIT, (int)Trigger::TRG_STOP, &Satellite::on_stop, this);

    // Failure mode transitions:
    fsm_.registerTransition(&ORBIT, &SAFE, (int)Trigger::TRG_INTERRUPT, &Satellite::on_interrupt, this);
    fsm_.registerTransition(&RUN, &SAFE, (int)Trigger::TRG_INTERRUPT, &Satellite::on_interrupt, this);

    fsm_.registerTransition(&NEW, &ERROR, (int)Trigger::TRG_FAILURE, &Satellite::on_failure, this);
    fsm_.registerTransition(&INIT, &ERROR, (int)Trigger::TRG_FAILURE, &Satellite::on_failure, this);
    fsm_.registerTransition(&ORBIT, &ERROR, (int)Trigger::TRG_FAILURE, &Satellite::on_failure, this);
    fsm_.registerTransition(&RUN, &ERROR, (int)Trigger::TRG_FAILURE, &Satellite::on_failure, this);
    fsm_.registerTransition(&SAFE, &ERROR, (int)Trigger::TRG_FAILURE, &Satellite::on_failure, this);

    // Recovery transitions - nothing to do from SAFE to INIT
    fsm_.registerTransition(&SAFE, &INIT, (int)Trigger::TRG_RECOVER);
    // Recovery transitions - same to do as initialization from ERROR to INIT
    fsm_.registerTransition(&ERROR, &INIT, (int)Trigger::TRG_RESET, &Satellite::on_initialize, this);

    // Now register our command handler callback with the CSCP server:
    cscp_server_.setCallback(&Satellite::handleCommand, this);

    // Register the state-change handler with the heartbeat generator:
    fsm_.setTransitionCallback(&CHPBeater::send_extrasystole, &chp_heartbeats_);
}

void Satellite::enable_reconfiguration() {
    fsm_.registerTransition(&ORBIT, &ORBIT, (int)Trigger::TRG_RECONFIGURE, &Satellite::on_reconfigure, this);
    can_reconfigure_ = true;
}

std::function<void(bool, IPAddress, uint16_t)> Satellite::getHeartbeatCallback() {
    return std::bind(&CHPStethoscope::handle_subscriptions,
                     &chp_listener_,
                     std::placeholders::_1,
                     std::placeholders::_2,
                     std::placeholders::_3);
}

void Satellite::begin() {
    // Start listening for commands
    cscp_server_.begin();
    // Start sending heartbeats
    chp_heartbeats_.begin();
}

bool Satellite::update() {
    // Check for new commands on the CSCP interface and process them
    bool retval = cscp_server_.update();
    // Check if we need to send a heartbeat out
    retval |= chp_heartbeats_.update();
    // Process incoming heartbeats
    retval |= chp_listener_.update();

    // Update the FSM state, i.e. execute the on_state method
    fsm_.update();
    return retval;
}

std::pair<CSCPServer::MessageType, std::string>
Satellite::handleCommand(const std::string& command, const std::variant<std::monostate, Configuration, uint32_t>& payload) {

    LOG(DEBUG, "CSCP", "Processing transition or command " + command);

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
        LOG(WARNING, "CSCP", "Unknown transition or command " + command);
        return {CSCPServer::MessageType::UNKNOWN, "Unknown transition or command"};
    }

    if(!can_reconfigure_ && cmd->second == Trigger::TRG_RECONFIGURE) {
        LOG(INFO, "CSCP", "Satellite does not support reconfiguration");
        return {CSCPServer::MessageType::NOTIMPLEMENTED, "Transition reconfigure is not implemented by this satellite"};
    }

    // Trigger transition
    LOG(DEBUG, "CSCP", "Triggering transition " + std::to_string((int)cmd->second));
    if(fsm_.trigger((int)cmd->second, payload)) {
        return {CSCPServer::MessageType::SUCCESS, "Transition successfully initiated"};
    }

    return {CSCPServer::MessageType::INVALID, "Invalid transition for current state"};
}

void Satellite::interrupt(const std::string& status) {
    setStatus(status);
    LOG(WARNING, "CSCP", "Interrupting, status: " + status);
    fsm_.trigger((int)Trigger::TRG_INTERRUPT);
}

void Satellite::fail(const std::string& status) {
    setStatus(status);
    LOG(CRITICAL, "CSCP", "Failure, status: " + status);
    fsm_.trigger((int)Trigger::TRG_FAILURE);
}

bool Satellite::on_initialize(const std::variant<std::monostate, Configuration, uint32_t>& payload) {
    if(!std::holds_alternative<Configuration>(payload)) {
        return false;
    }
    initializing(std::get<Configuration>(payload));
    return true;
}

bool Satellite::on_launch(const std::variant<std::monostate, Configuration, uint32_t>&) {
    launching();
    return true;
}

bool Satellite::on_land(const std::variant<std::monostate, Configuration, uint32_t>&) {
    landing();
    return true;
}

bool Satellite::on_reconfigure(const std::variant<std::monostate, Configuration, uint32_t>& payload) {
    if(!std::holds_alternative<Configuration>(payload)) {
        return false;
    }
    reconfiguring(std::get<Configuration>(payload));
    return true;
}

bool Satellite::on_start(const std::variant<std::monostate, Configuration, uint32_t>& payload) {
    if(!std::holds_alternative<uint32_t>(payload)) {
        return false;
    }
    starting(std::get<uint32_t>(payload));
    return true;
}

bool Satellite::on_stop(const std::variant<std::monostate, Configuration, uint32_t>&) {
    stopping();
    return true;
}

bool Satellite::on_interrupt(const std::variant<std::monostate, Configuration, uint32_t>&) {
    interrupting();
    return true;
}
bool Satellite::on_failure(const std::variant<std::monostate, Configuration, uint32_t>&) {
    failing();
    return true;
}
