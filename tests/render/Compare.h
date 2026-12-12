#pragma once

// How the null check compares two renders of a scene (docs/performance.md, "Null check"): bit-identical
// is "exact"; otherwise the worst sample deviation, in dBFS, is held to the quality bar. The Detection
// Level readings compare the same way, their deviation in dB read as the quality bar's dBFS.

#include "plugkit/test/Render.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <vector>

namespace eq1::test
{

// How a render compares with its reference: plugkit's (plugkit/test/Render.h), the code eq1 and comp1 lifted there.
using plugkit::test::Comparison;
using plugkit::test::compare;

// The Detection Level readings, in double, compare the same way. plugkit's compare takes float samples only.
inline Comparison compare (const std::vector<double>& a, const std::vector<double>& b)
{
    if (a.size() != b.size())
        return { .exact = false, .sameLength = false, .worstDb = std::numeric_limits<double>::infinity() };
    double worst = 0.0;
    for (size_t i = 0; i < a.size(); ++i)
        worst = std::max (worst, std::abs (a[i] - b[i]));
    if (worst == 0.0)
        return { .exact = true };
    return { .exact = false, .sameLength = true, .worstDb = 20.0 * std::log10 (worst) };
}

} // namespace eq1::test
