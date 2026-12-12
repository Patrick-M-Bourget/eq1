#pragma once

// How the null check compares two renders of a scene (docs/performance.md, "Null check"): bit-identical
// is "exact"; otherwise the worst sample deviation, in dBFS, is held to the quality bar. The Detection
// Level readings compare the same way, their deviation in dB read as the quality bar's dBFS.

#include "plugkit/test/Render.h"

namespace eq1::test
{

// How a render compares with its reference, and the Detection Level readings, in double, with theirs: plugkit's
// (plugkit/test/Render.h), the code eq1 and comp1 lifted there.
using plugkit::test::Comparison;
using plugkit::test::compare;

} // namespace eq1::test
