#include "device/state_machine.hpp"

namespace device {
namespace {

struct Transition {
    State from;
    Event event;
    State to;
};

constexpr Transition transitions[] = {
    {State::initializing, Event::valid_sample, State::normal},
    {State::initializing, Event::warning_detected, State::warning},
    {State::initializing, Event::critical_detected, State::fault},
    {State::normal, Event::warning_detected, State::warning},
    {State::normal, Event::critical_detected, State::fault},
    {State::warning, Event::critical_detected, State::fault},
    {State::warning, Event::conditions_cleared, State::recovering},
    {State::fault, Event::conditions_cleared, State::recovering},
    {State::recovering, Event::warning_detected, State::warning},
    {State::recovering, Event::critical_detected, State::fault},
    {State::recovering, Event::recovery_confirmed, State::normal},
};

}  // namespace

bool StateMachine::apply(Event event) noexcept {
    if (event == Event::shutdown && state_ != State::offline) {
        state_ = State::offline;
        return true;
    }
    for (const auto& transition : transitions) {
        if (transition.from == state_ && transition.event == event) {
            state_ = transition.to;
            return true;
        }
    }
    return false;
}

std::string_view state_name(State state) {
    switch (state) {
        case State::initializing:
            return "INITIALIZING";
        case State::normal:
            return "NORMAL";
        case State::warning:
            return "WARNING";
        case State::fault:
            return "FAULT";
        case State::recovering:
            return "RECOVERING";
        case State::offline:
            return "OFFLINE";
    }
    return "UNKNOWN";
}

std::string_view event_name(Event event) {
    switch (event) {
        case Event::valid_sample:
            return "valid_sample";
        case Event::warning_detected:
            return "warning_detected";
        case Event::critical_detected:
            return "critical_detected";
        case Event::conditions_cleared:
            return "conditions_cleared";
        case Event::recovery_confirmed:
            return "recovery_confirmed";
        case Event::shutdown:
            return "shutdown";
    }
    return "unknown";
}

}  // namespace device
