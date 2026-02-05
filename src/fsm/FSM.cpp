/**
 * @file
 * @brief MicroSat Finite State Machine implementation
 *
 * @copyright Copyright (c) 2024 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#include "FSM.h"

#include "log.h"

FSM::State::State(const std::string& name, uint8_t code)
    : name_(name), code_(code), on_enter(nullptr), on_state(nullptr), on_exit(nullptr) {}

FSM::FSM(State* initial_state) : m_current_state(initial_state) {}

FSM::Transition FSM::create_transition(State* state_from,
                                       State* state_to,
                                       int event,
                                       std::function<bool(const CSCPServer::Payload&)> on_transition) {
    Transition t;
    t.state_from = state_from;
    t.state_to = state_to;
    t.event = event;
    t.on_transition = on_transition;

    return t;
}

bool FSM::trigger(int event, const CSCPServer::Payload& payload) {
    if(m_initialized) {
        // Find the transition with the current state and given event.
        for(const auto& transition : m_transitions) {
            if(transition.state_from == m_current_state && transition.event == event) {
                perform_transition(&transition, payload);
                return true;
            }
        }
    }

    return false;
}

void FSM::update() {
    // first run must exec first state "on_enter"
    if(!m_initialized) {
        m_initialized = true;
        if(m_current_state->on_enter != nullptr) {
            m_current_state->on_enter();
        }
    }

    if(m_current_state->on_state != nullptr) {
        m_current_state->on_state();
    }
}

bool FSM::perform_transition(const Transition* transition, const CSCPServer::Payload& payload) {

    // Execute the handlers in the correct order.
    if(transition->state_from->on_exit != nullptr) {
        transition->state_from->on_exit();
    }

    if(transition->on_transition != nullptr) {
        if(!transition->on_transition(payload)) {
            return false;
        }
    }

    if(transition->state_to->on_enter != nullptr) {
        transition->state_to->on_enter();
    }

    m_current_state = transition->state_to;

    // Announce new state
    LOG(STATUS, "FSM", "New state: " + m_current_state->getName());
    transition_callback_(m_current_state->getCode());

    return true;
}
