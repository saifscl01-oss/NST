// "Click through and it sounds good" factory presets.
//
// A preset sets the harmony mode, the voices and the mix, but never the
// key, scale or chord: those belong to the song, so browsing presets
// keeps everything in key.
#pragma once

#include "EngineParams.h"

namespace nsth
{

struct FactoryPresetInfo
{
    const char* name;
    const char* category;
    const char* description;
};

int numFactoryPresets();
FactoryPresetInfo factoryPresetInfo (int index);

// Applies preset `index` to p, leaving key/scale/chord/quality untouched.
void applyFactoryPreset (int index, EngineParams& p);

} // namespace nsth
