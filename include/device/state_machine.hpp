#pragma once

#include <string_view>

namespace device {

enum class State { initializing, normal, warning, fault, recovering, offline };
enum class Event {
    valid_sample,
    warning_detected,
    critical_detected,
    conditions_cleared,
    recovery_confirmed,
    shutdown,
};

std::string_view state_name(State state);
std::string_view event_name(Event event);

class StateMachine {
   public:
    State state() const noexcept { return state_; }

    // Returns true when the event changes state.
    bool apply(Event event) noexcept;

   private:
    State state_ = State::initializing;
};

}  // namespace device
