#include "AmpModel.h"
#include <BinaryData.h>

namespace lvas
{
std::vector<AmpModel> loadBuiltInAmps()
{
    std::vector<AmpModel> amps;
    for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
    {
        int size = 0;
        const auto* data = BinaryData::getNamedResource (BinaryData::namedResourceList[i], size);
        const auto json = juce::JSON::parse (juce::String::fromUTF8 (data, size));

        AmpModel amp;
        const auto r = parseAmpModel (json, amp);
        jassert (r.wasOk()); // a broken Amps/*.json file; AmpTool test reports details
        if (r.wasOk())
            amps.push_back (std::move (amp));
    }
    std::sort (amps.begin(), amps.end(), [] (const AmpModel& a, const AmpModel& b) { return a.order < b.order; });
    return amps;
}
} // namespace lvas
