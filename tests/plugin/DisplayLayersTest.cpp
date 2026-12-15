// The EQ display's grid, edge fades, curves, handles and ghost are plugkit's, tested there (its tests/ui/
// DisplayLayersTest.cpp and EqLayersTest.cpp, which began as eq1's). This keeps eq1's picture of them.

#include "EditorHarness.h"

#include <catch2/catch_test_macros.hpp>

TEST_CASE ("Display Range screenshot: the editor at 6 dB with one Bell", "[.screens]")
{
    harness::OpenEq1Editor host;
    host.editor->setSize (1200, 760);
    host.processor.setAnalyzerSettings ({ .showPreEq = false, .showPostEq = false });
    host.processor.setDisplayRangeDb (6);
    host.addBand (1, 1000.0f, 3.0f);
    host.settleAnimations();
    harness::writeSnapshot (*host.editor, "display-range-6");
}
