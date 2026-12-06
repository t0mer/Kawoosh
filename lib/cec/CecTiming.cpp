#include "CecTiming.h"

namespace cec {

CEC_IRAM PulseKind classifyLow(uint32_t lowUs) {
    if (lowUs >= START_LOW_MIN_US && lowUs <= START_LOW_MAX_US) {
        return PulseKind::Start;
    }
    if (lowUs >= ZERO_LOW_MIN_US && lowUs <= ZERO_LOW_MAX_US) {
        return PulseKind::Zero;
    }
    if (lowUs >= ONE_LOW_MIN_US && lowUs <= ONE_LOW_MAX_US) {
        return PulseKind::One;
    }
    return PulseKind::Invalid;
}

CEC_IRAM bool inSampleWindow(uint32_t sampleUs) {
    return sampleUs >= SAMPLE_POINT_MIN_US && sampleUs <= SAMPLE_POINT_MAX_US;
}

}  // namespace cec
