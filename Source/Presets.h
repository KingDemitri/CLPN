// Factory presets: Style -> Preset. Only the listed values change; everything else uses defaults.
#pragma once
#include <vector>
#include <utility>

namespace clpn {

struct FactoryPreset
{
    const char* style;
    const char* name;
    std::vector<std::pair<const char*, float>> values;
};

inline const std::vector<FactoryPreset>& factoryPresets()
{
    static const std::vector<FactoryPreset> p = {
        { "Init", "Default", {} },

        { "Master", "Transparent Peaks", { { "inputGain", 0.0f }, { "rmsOn", 0 }, { "knee", 0 } } },
        { "Master", "Loud and Clean", { { "inputGain", 3.0f }, { "headroom", 6.0f }, { "color", 20 }, { "ceiling", -0.3f }, { "knee", 10 } } },
        { "Master", "Glue and Push", { { "inputGain", 4.0f }, { "headroom", 0.0f }, { "color", 50 }, { "ceiling", -0.3f }, { "knee", 20 } } },
        { "Master", "Slammed", { { "inputGain", 8.0f }, { "headroom", -4.0f }, { "color", 40 }, { "ceiling", -0.3f }, { "knee", 0 } } },

        { "Drums", "Snap", { { "inputGain", 6.0f }, { "rmsOn", 0 }, { "knee", 0 } } },
        { "Drums", "Crack", { { "inputGain", 6.0f }, { "headroom", 6.0f }, { "color", 30 }, { "knee", 15 },
                               { "peakFilters", 1 }, { "peakLow", 150.0f }, { "peakHigh", 8000.0f } } },
        { "Drums", "Room Crush", { { "inputGain", 10.0f }, { "headroom", -10.0f }, { "color", 70 }, { "knee", 40 }, { "mix", 60 } } },
        { "Drums", "Parallel Smash", { { "inputGain", 14.0f }, { "headroom", -6.0f }, { "color", 50 }, { "knee", 0 }, { "mix", 35 } } },

        { "808 and Bass", "808 Warmth", { { "inputGain", 4.0f }, { "headroom", -4.0f }, { "color", 100 }, { "knee", 60 } } },
        { "808 and Bass", "808 Grit", { { "inputGain", 9.0f }, { "headroom", -8.0f }, { "color", 80 }, { "knee", 0 } } },
        { "808 and Bass", "Clean Sub Mid Bite", { { "inputGain", 8.0f }, { "rmsFilters", 1 }, { "rmsLow", 120.0f }, { "headroom", -6.0f }, { "color", 60 },
                                                   { "peakFilters", 1 }, { "peakLow", 120.0f }, { "knee", 10 } } },
        { "808 and Bass", "Round Peaks", { { "inputGain", 3.0f }, { "rmsOn", 0 }, { "knee", 100 } } },

        { "Mix Bus", "Gentle Catch", { { "inputGain", 1.0f }, { "headroom", 6.0f }, { "color", 30 }, { "ceiling", -1.0f }, { "knee", 25 } } },
        { "Mix Bus", "Tape-ish Color", { { "inputGain", 2.0f }, { "headroom", 0.0f }, { "color", 100 }, { "peakOn", 0 } } },

        { "Creative", "Mid Band Fuzz", { { "inputGain", 18.0f }, { "headroom", -12.0f }, { "color", 100 }, { "rmsFilters", 1 }, { "rmsLow", 400.0f }, { "rmsHigh", 3000.0f },
                                         { "knee", 50 }, { "ceiling", -6.0f }, { "outputGain", 4.0f } } },
        { "Creative", "What Gets Cut", { { "inputGain", 9.0f }, { "rmsOn", 0 }, { "audition", 1 } } },
    };
    return p;
}

} // namespace clpn
