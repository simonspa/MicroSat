#include "FSM.h"

FSM::State::State(const std::string& name, uint8_t code, void (*on_enter)(), void (*on_state)(), void (*on_exit)())
    : name_(name), code_(code), on_enter(on_enter), on_state(on_state), on_exit(on_exit) {}

FSM::FSM(State* initial_state) : m_current_state(initial_state) {}

FSM::~FSM() {
    free(m_transitions);
    m_transitions = nullptr;
}

void FSM::registerTransition(State* state_from, State* state_to, int event, void (*on_transition)()) {
    if(state_from == nullptr || state_to == nullptr) {
        return;
    }

    Transition transition = FSM::create_transition(state_from, state_to, event, on_transition);
    m_transitions = (Transition*)realloc(m_transitions, (m_num_transitions + 1) * sizeof(Transition));
    m_transitions[m_num_transitions] = transition;
    m_num_transitions++;
}

FSM::Transition FSM::create_transition(State* state_from, State* state_to, int event, void (*on_transition)()) {
    Transition t;
    t.state_from = state_from;
    t.state_to = state_to;
    t.event = event;
    t.on_transition = on_transition;

    return t;
}

bool FSM::trigger(int event) {
    if(m_initialized) {
        // Find the transition with the current state and given event.
        for(int i = 0; i < m_num_transitions; ++i) {
            if(m_transitions[i].state_from == m_current_state && m_transitions[i].event == event) {
                perform_transition(&(m_transitions[i]));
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

void FSM::perform_transition(Transition* transition) {

    // Execute the handlers in the correct order.
    if(transition->state_from->on_exit != nullptr) {
        transition->state_from->on_exit();
    }

    if(transition->on_transition != nullptr) {
        transition->on_transition();
    }

    if(transition->state_to->on_enter != nullptr) {
        transition->state_to->on_enter();
    }

    m_current_state = transition->state_to;

    // Announce new state
    transition_callback_(m_current_state->getCode());
}
