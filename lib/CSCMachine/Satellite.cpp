#include "Satellite.h"

#define DEBUGLOG_DEFAULT_LOG_LEVEL_TRACE
#include <DebugLog.h>

std::map<std::string, Satellite::Trigger> Satellite::commands {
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
    fsm_.add_transition(&NEW, &INIT, (int)Trigger::INITIALIZE, &on_initialize);
    fsm_.add_transition(&INIT, &ORBIT, (int)Trigger::LAUNCH, &on_launch);
    fsm_.add_transition(&ORBIT, &INIT, (int)Trigger::LAND, &on_land);
    fsm_.add_transition(&ORBIT, &RUN, (int)Trigger::START, &on_start);
    fsm_.add_transition(&RUN, &ORBIT, (int)Trigger::STOP, &on_stop);

    // Failure mode transitions:
    fsm_.add_transition(&ORBIT, &SAFE, (int)Trigger::INTERRUPT, &on_interrupt);
    fsm_.add_transition(&RUN, &SAFE, (int)Trigger::INTERRUPT, &on_interrupt);

    fsm_.add_transition(&NEW, &ERROR, (int)Trigger::FAILURE, &on_failure);
    fsm_.add_transition(&INIT, &ERROR, (int)Trigger::FAILURE, &on_failure);
    fsm_.add_transition(&ORBIT, &ERROR, (int)Trigger::FAILURE, &on_failure);
    fsm_.add_transition(&RUN, &ERROR, (int)Trigger::FAILURE, &on_failure);
    fsm_.add_transition(&SAFE, &ERROR, (int)Trigger::FAILURE, &on_failure);

    // Recovery transitions - nothing to do from SAFE to INIT
    fsm_.add_transition(&SAFE, &INIT, (int)Trigger::RECOVER, NULL);
    // Recovery transitions - same to do as initialization from ERROR to INIT
    fsm_.add_transition(&ERROR, &INIT, (int)Trigger::RESET, &on_initialize);
}

bool Satellite::trigger(const std::string& command) {
    auto cmd = commands.find(command);

    // Command not found
    if(cmd == commands.end()) {
        return false;
    }

    // Trigger transition
    // FIXME log here
    // FIXME catch invalid transitions!
    fsm_.trigger((int)cmd->second);
    return true;
}

void Satellite::trigger(Trigger event) {
    LOG_DEBUG("Triggering transition ", (int)event);
    fsm_.trigger((int)event);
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
