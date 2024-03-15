#pragma once

#include <array>
#include <set>
#include <stdint.h>
#include <string>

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

    Satellite();

    void run_machine() { fsm_.run_machine(); }
    void trigger(Trigger event) { fsm_.trigger((int)event); }

private:
    static void running();

    static void on_initialize();
    static void on_launch();
    static void on_land();
    static void on_start();
    static void on_stop();

    static void on_interrupt();
    static void on_failure();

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
