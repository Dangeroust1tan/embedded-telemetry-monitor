#pragma once

#include "telemetry/sample.hpp"

namespace device {

// Called only by the sampling thread. A hardware implementation can own its bus here.
class SensorSource {
   public:
    virtual ~SensorSource() = default;
    virtual telemetry::Readings sample() = 0;
};

}  // namespace device
