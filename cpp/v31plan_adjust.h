#pragma once
// Q2 adapter: search layer arms v31plan::armed before an eval when it wants the long-plan head read for that
// position; v6compact::score() then reuses its already-computed h2[460] hidden + geo lanes (no recompute) and
// fills lastOut = {D2,D4,D8,DM}; ready=true marks the read valid. When not armed, cost is one predictable branch.
#include "v31plan.h"

namespace v31plan {
inline thread_local float lastOut[4] = {0.f, 0.f, 0.f, 0.f};
inline thread_local bool armed = false;
inline thread_local bool ready = false;
}  // namespace v31plan