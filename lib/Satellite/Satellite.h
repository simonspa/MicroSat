#pragma once

#include <array>
#include <map>
#include <set>
#include <stdint.h>
#include <string>

#include <NTPClient.h>
#include "CSCPServer.h"
#include "Fsm.h"

class Satellite {
    friend Fsm;
    friend State;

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

    static std::map<std::string, Trigger> commands;

    Satellite(const std::string& host_name = "", NTPClient* ntp_client = nullptr);

    void begin() { cscp_server_.begin(); }

    uint16_t getCommandPort() { return cscp_server_.getPort(); }

    bool run_machine() {
        fsm_.run_machine();
        return cscp_server_.update();
    }

    bool trigger(const std::string& command);

private:
    void trigger(Trigger event);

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
    Fsm fsm_;

    // Steady states:
    State NEW {NULL, NULL, NULL};
    State INIT {NULL, NULL, NULL};
    State ORBIT {NULL, NULL, NULL};
    State RUN {NULL, &running, NULL};
    State SAFE {NULL, NULL, NULL};
    State ERROR {NULL, NULL, NULL};

    // Transitional states:
};
