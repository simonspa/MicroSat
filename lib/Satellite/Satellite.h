#pragma once

#include <array>
#include <map>
#include <set>
#include <stdint.h>
#include <string>

#include <CHPBeater.h>
#include <NTPClient.h>
#include "CSCPServer.h"
#include "FSM.h"

class Satellite {
    friend FSM;
    friend FSM::State;

public:
    enum class Trigger : int {
        TRG_INITIALIZE = 1,
        TRG_LAUNCH = 2,
        TRG_LAND = 3,
        TRG_RECONFIGURE = 4,
        TRG_START = 5,
        TRG_STOP = 6,
        TRG_INTERRUPT = 7,
        TRG_FAILURE = 8,
        TRG_RECOVER = 9,
        TRG_RESET = 10,
    };

    std::map<std::string, Trigger> transitions {
        {"initialize",  Satellite::Trigger::TRG_INITIALIZE },
        {"launch",      Satellite::Trigger::TRG_LAUNCH     },
        {"land",        Satellite::Trigger::TRG_LAND       },
        {"reconfigure", Satellite::Trigger::TRG_RECONFIGURE},
        {"start",       Satellite::Trigger::TRG_START      },
        {"stop",        Satellite::Trigger::TRG_STOP       },
        {"recover",     Satellite::Trigger::TRG_RECOVER    },
        {"reset",       Satellite::Trigger::TRG_RESET      },
    };

    Satellite(const std::string& host_name = "", NTPClient* ntp_client = nullptr);

    void begin() { cscp_server_.begin(); }
    bool update();

    uint16_t getCommandPort() { return cscp_server_.getPort(); }
    uint16_t getHeartbeatPort() { return chp_heartbeats_.getPort(); }
    std::string getName() const { return cscp_server_.getHostname(); };
    std::string getVersion() const { return std::string(GIT_VERSION); };
    std::string getState() const { return fsm_.getState()->getName(); };
    std::string getStatus() const { return status_; }

    std::pair<CSCPServer::MessageType, std::string> handleCommand(const std::string& command);

    void setStatus(const std::string& status) { status_ = status; }

    // These transitions cannot be triggered via CSCPServer but only from code
    void interrupt();
    void fail();

protected:
    /**
     * \brief Enable reconfiguration transition for this satellite
     * \details This transition is optional and needs to be activated by the satellite
     */
    void enable_reconfiguration();

    virtual void running() {};

    virtual void on_initialize(int param) {};
    virtual void on_launch(int param) {};
    virtual void on_land(int param) {};
    virtual void on_reconfigure(int param) {};
    virtual void on_start(int param) {};
    virtual void on_stop(int param) {};
    virtual void on_interrupt(int param) {};
    virtual void on_failure(int param) {};

private:
    // Command receiver
    CSCPServer cscp_server_;
    // Finite state machine
    FSM fsm_;
    // Heartbeat generator:
    CHPBeater chp_heartbeats_;

    // Status string
    std::string status_ {};
    bool can_reconfigure_ {false};

    // Steady states:
    FSM::State NEW {"NEW", 0x10};
    FSM::State INIT {"INIT", 0x20};
    FSM::State ORBIT {"ORBIT", 0x30};
    FSM::State RUN {"RUN", 0x40, &Satellite::running, this};
    FSM::State SAFE {"SAFE", 0xE0};
    FSM::State ERROR {"ERROR", 0xF0};

    // Transitional states:
};
