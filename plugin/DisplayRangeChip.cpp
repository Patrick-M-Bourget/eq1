#include "DisplayRangeChip.h"

#include "PluginProcessor.h"

namespace eq1
{

DisplayRangeChip::DisplayRangeChip (PluginProcessor& processor)
    : staple::DisplayRangeChip ([&processor] { return processor.displayRangeDb(); }, [&processor] (int db) { processor.setDisplayRangeDb (db); })
{
}

} // namespace eq1
