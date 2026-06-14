#include "PresetManager.h"

// ── Factory presets ────────────────────────────────────────────────────────
// Physical values: Delay(ms), Rate(Hz), Depth(%), Feedback(%), Mix(%),
// Level(dB), Spread(0/1 switch), Sync(0/1 switch)
extern constexpr Preset kFactoryPresets[] = {
    // name             Delay  Rate   Depth  Fdbk   Mix   Level  Spread Sync
    {"Elec. Guitar",   { 1.6f,  1.2f,  50.0f,  50.0f, 50.0f,  0.0f, 0.0f, 0.0f }},
    {"Subtle Flange",  { 5.0f,  0.5f,  25.0f,  30.0f, 35.0f,  0.0f, 0.0f, 0.0f }},
    {"Deep Flange",    { 3.0f,  0.3f,  75.0f,  50.0f, 50.0f,  0.0f, 0.0f, 0.0f }},
    {"Jet Flange",     { 1.5f,  0.15f, 90.0f,  75.0f, 60.0f,  0.0f, 0.0f, 0.0f }},
    {"Vibrato",        { 3.0f,  2.0f,  100.0f, 0.0f,  100.0f, 0.0f, 0.0f, 0.0f }},
    {"Chorus-ish",     { 8.0f,  1.2f,  50.0f,  20.0f, 40.0f,  0.0f, 0.0f, 0.0f }},
    {"Wide Stereo",    { 4.0f,  0.7f,  40.0f,  40.0f, 45.0f,  0.0f, 1.0f, 0.0f }},
    {"Resonant",       { 2.0f,  0.4f,  50.0f,  85.0f, 50.0f,  0.0f, 0.0f, 0.0f }},
};
extern constexpr int kFactoryPresetsCount = (int)(sizeof(kFactoryPresets) / sizeof(kFactoryPresets[0]));
