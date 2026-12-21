#pragma once
#include <cmath>

namespace OpenWater
{
// Keep this beside the weather clock. One gauge per exposed domain.
// A frame of drizzle can be smaller than one ULP of a single depth.
// Accumulate in double, release binary steps and keep the fraction.
struct RainGauge
{
    static constexpr double StepMm=1000.0/262144;
    double remainderMm=0;

    // The callback receives the depth in millimetres. False means no
    // change to the gauge or domain. Retry the same interval later.
    template<class Deposit>
    bool Advance(double mmPerHour,double seconds,Deposit deposit)
    {
        if (!(mmPerHour>=0 && mmPerHour<=500 && seconds>=0 && seconds<=600)) return false;
        const double total=remainderMm+mmPerHour*seconds/3600;
        const double depth=std::floor(total/StepMm)*StepMm;
        if (depth>0 && !deposit(float(depth))) return false;
        remainderMm=total-depth;
        return true;
    }
};
}
