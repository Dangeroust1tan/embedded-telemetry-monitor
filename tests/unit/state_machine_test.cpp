#include "device/state_machine.hpp"

#include <gtest/gtest.h>

#include <array>

namespace {

using device::Event;
using device::State;
using device::StateMachine;

StateMachine machine_in(State state) {
    StateMachine machine;
    switch (state) {
        case State::initializing:
            break;
        case State::normal:
            machine.apply(Event::valid_sample);
            break;
        case State::warning:
            machine.apply(Event::warning_detected);
            break;
        case State::fault:
            machine.apply(Event::critical_detected);
            break;
        case State::recovering:
            machine.apply(Event::critical_detected);
            machine.apply(Event::conditions_cleared);
            break;
        case State::offline:
            machine.apply(Event::shutdown);
            break;
    }
    return machine;
}

TEST(StateMachineTest, StartsInitializing) {
    const StateMachine machine;
    EXPECT_EQ(machine.state(), State::initializing);
}

TEST(StateMachineTest, EnforcesEveryStateEventCombination) {
    constexpr std::array states{State::initializing, State::normal,     State::warning,
                                State::fault,        State::recovering, State::offline};
    constexpr std::array events{Event::valid_sample,       Event::warning_detected,
                                Event::critical_detected,  Event::conditions_cleared,
                                Event::recovery_confirmed, Event::shutdown};
    constexpr State expected[][events.size()] = {
        {State::normal, State::warning, State::fault, State::initializing, State::initializing,
         State::offline},
        {State::normal, State::warning, State::fault, State::normal, State::normal, State::offline},
        {State::warning, State::warning, State::fault, State::recovering, State::warning,
         State::offline},
        {State::fault, State::fault, State::fault, State::recovering, State::fault, State::offline},
        {State::recovering, State::warning, State::fault, State::recovering, State::normal,
         State::offline},
        {State::offline, State::offline, State::offline, State::offline, State::offline,
         State::offline},
    };
    for (std::size_t s = 0; s < states.size(); ++s) {
        for (std::size_t e = 0; e < events.size(); ++e) {
            SCOPED_TRACE(testing::Message() << device::state_name(states[s]) << " + "
                                            << device::event_name(events[e]));
            auto machine = machine_in(states[s]);
            ASSERT_EQ(machine.state(), states[s]);
            EXPECT_EQ(machine.apply(events[e]), expected[s][e] != states[s]);
            EXPECT_EQ(machine.state(), expected[s][e]);
        }
    }
}

}  // namespace
