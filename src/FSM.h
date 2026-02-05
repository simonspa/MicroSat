/**
 * @file
 * @brief MicroSat Finite State Machine
 *
 * @copyright Copyright (c) 2024 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#pragma once

#include <functional>
#include <string>
#include <vector>

#include "config/Configuration.h"
#include "cscp/CSCPServer.h"

class FSM {
public:
    /**
     * \class State
     * \brief Describes a state of the finite state machine with entry and exit actions and state callback
     */
    class State {
        friend class FSM;
        friend class Transition;

    public:
        /**
         * \brief Constructor for a state with no attached actions
         *
         * \param name Human-readable name of the transitions
         * \param code Integer code identifier if this transition
         */
        State(const std::string& name, uint8_t code);

        /**
         * \brief Constructor for a state with an "on_state" method called while FSM is in this state
         *
         * \param name Human-readable name of the transitions
         * \param code Integer code identifier if this transition
         * \param state State callback, called while remaining in this state
         * \param objptr Object pointer to bind function call to
         */
        template <typename fct, typename obj>
        State(const std::string& name, uint8_t code, fct state, obj objptr)
            : name_(name), code_(code), on_state(std::bind(state, objptr)) {};

        /**
         * \brief Constructor for a state with entry, exit actions and "on_state" method called while FSM is in this state
         *
         * \param name Human-readable name of the transitions
         * \param code Integer code identifier if this transition
         * \param enter State entry action
         * \param state State callback, called while remaining in this state
         * \param exit State exit action
         * \param objptr Object pointer to bind function calls to
         */
        template <typename fct, typename obj>
        State(const std::string& name, uint8_t code, fct enter, fct state, fct exit, obj objptr)
            : name_(name), code_(code), on_enter(std::bind(enter, objptr)), on_state(std::bind(state, objptr)),
              on_exit(std::bind(exit, objptr)) {};

        /**
         * \brief Return human-readable name of this state
         * \return Name as string
         */
        std::string getName() const { return name_; }

        /**
         * \brief Return identifier code of this state
         * \return Integer state identifier
         */
        uint8_t getCode() const { return code_; }

    private:
        // Human-readable name and identifier code:
        std::string name_ {};
        uint8_t code_ {};

        // Callbacks
        std::function<void()> on_enter;
        std::function<void()> on_state;
        std::function<void()> on_exit;
    };

    /**
     * \brief Finite State machine
     *
     * \param initial_state Initial state of the FSM upon startup
     */
    FSM(State* initial_state);
    ~FSM() = default;

    /**
     * \brief Register a new transition for the state machine
     *
     * \param state_from State from which this transition can be triggered
     * \param state_to State into which this transition leads
     * \param event Trigger for this transition
     * \param on_transition Transition action callback
     */
    template <typename fct, typename obj>
    void registerTransition(State* state_from, State* state_to, int event, fct fon_transition, obj object_pointer) {
        if(state_from == nullptr || state_to == nullptr) {
            return;
        }

        m_transitions.emplace_back(FSM::create_transition(
            state_from, state_to, event, std::bind(fon_transition, object_pointer, std::placeholders::_1)));
    };

    /**
     * \brief Register a new transition without transition action for the state machine
     *
     * \param state_from State from which this transition can be triggered
     * \param state_to State into which this transition leads
     * \param event Trigger for this transition
     */
    void registerTransition(State* state_from, State* state_to, int event) {
        if(state_from == nullptr || state_to == nullptr) {
            return;
        }

        m_transitions.emplace_back(FSM::create_transition(state_from, state_to, event, nullptr));
    };

    /**
     * \brief Trigger a transition
     *
     * \param event Transition trigger to be processed
     * \param payload Payload for the transition
     * \return True if transition was successfully found and processed, else false
     */
    bool trigger(int event, const CSCPServer::Payload& payload = {});

    /**
     * \brief Update routine for the state machine, this calls the state callbacks which are executed in every loop iteration
     * while remaining in the respective state
     */
    void update();

    /**
     * \brief Return the current state of the FSM
     * \return Current state
     */
    State* getState() const { return m_current_state; };

    template <typename fct, typename obj> void setTransitionCallback(fct function_pointer, obj object_pointer) {
        transition_callback_ = std::bind(function_pointer, object_pointer, std::placeholders::_1);
    };

private:
    /**
     * \class Transition
     * \brief Defines a transition between two states of the FSM with a trigger and an optional transition callback
     */
    class Transition {
    public:
        State* state_from;
        State* state_to;
        int event;
        std::function<bool(const CSCPServer::Payload&)> on_transition;
    };

    /**
     * \brief Generator helper method to create new transitions
     *
     * \param state_from State from which this transition can be triggered
     * \param state_to State into which this transition leads
     * \param event Trigger for this transition
     * \param on_transition Transition action callback
     * \return Transition object
     */
    static Transition create_transition(State* state_from,
                                        State* state_to,
                                        int event,
                                        std::function<bool(const CSCPServer::Payload&)> on_transition);

    /**
     * \brief Process transition from one to another state
     * \details This method calls exit, transition and entry callbacks and changes the current state of the FSM
     *
     * \param transition Transition to be processed
     * \param payload Payload for this transition
     */
    bool perform_transition(const Transition* transition, const CSCPServer::Payload& payload);

private:
    // Callback for transitions
    std::function<void(uint8_t state_code)> transition_callback_;

    // Current FSM state
    State* m_current_state;

    // Registered transitions
    std::vector<Transition> m_transitions;

    // Initialized flag
    bool m_initialized {false};
};
