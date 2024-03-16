#pragma once

#include <array>
#include <map>
#include <set>
#include <stdint.h>
#include <string>

#include <NTPClient.h>
#include "CSCPServer.h"
#include "FSM.h"

class Satellite {
    friend FSM;
    friend FSM::State;

public:
    enum class Trigger : int {
        INITIALIZE = 1,
        LAUNCH = 2,
        LAND = 3,
        START = 4,
        STOP = 5,
        INTERRUPT = 6,
        FAILURE = 7,
        RECOVER = 8,
        RESET = 9,
    };

    static std::map<std::string, Trigger> transitions;

    Satellite(const std::string& host_name = "", NTPClient* ntp_client = nullptr);

    void begin() { cscp_server_.begin(); }

    uint16_t getCommandPort() { return cscp_server_.getPort(); }

    bool update() {
        fsm_.update();
        return cscp_server_.update();
    }

    std::pair<CSCPServer::MessageType, std::string> handleCommand(const std::string& command);

private:
    static void running();

    static void on_initialize();
    static void on_launch();
    static void on_land();
    static void on_start();
    static void on_stop();

    static void on_interrupt();
    static void on_failure();

    // Command receiver
    CSCPServer cscp_server_;
    // Finite state machine
    FSM fsm_;

    // Steady states:
    FSM::State NEW {NULL, NULL, NULL};
    FSM::State INIT {NULL, NULL, NULL};
    FSM::State ORBIT {NULL, NULL, NULL};
    FSM::State RUN {NULL, &running, NULL};
    FSM::State SAFE {NULL, NULL, NULL};
    FSM::State ERROR {NULL, NULL, NULL};

    // Transitional states:
};
