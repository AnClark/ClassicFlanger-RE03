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
    // ── Extracted from the original DLL's program bank ─────────────────────
    // Source: the 12 named factory programs - records 0..11 of the 16x8
    // float table at 0x487808 (names at 0x4877c8), read back through the
    // original setProgram() copy loop. Converted from the original's
    // normalized 0..1 storage to physical units:
    //   Delay = 0.1*100^n ms, Rate = 0.05*200^n Hz, Depth = n*100 %,
    //   Feedback = (n-0.5)*200 %, Mix = n*100 %, Level = 30n-24 dB.
    // (Records 12..15 are the four "Your Sound Here" placeholders, not presets.)
    {"Electric Guitar #1",   { 3.981072f, 1.201125f, 50.0f, 70.0f, 50.0f, 0.0f, 1.0f, 1.0f }},
    {"Electric Guitar #2",   { 1.0f, 5.887039f, 30.0f, -60.0f, 50.0f, 0.0f, 1.0f, 0.0f }},
    {"Electric Guitar #3",   { 0.630957f, 3.465724f, 50.0f, -70.0f, 50.0f, 0.0f, 1.0f, 0.0f }},
    {"Electric Guitar #4",   { 0.398107f, 0.707107f, 80.0f, -80.0f, 50.0f, 0.0f, 1.0f, 0.0f }},
    {"Electric Guitar #5",   { 0.251189f, 7.672705f, 50.0f, 40.0f, 50.0f, 0.0f, 1.0f, 0.0f }},
    {"Electric Guitar #6",   { 1.584893f, 2.040286f, 100.0f, 20.0f, 50.0f, 0.0f, 1.0f, 0.0f }},
    {"Electric Guitar #7",   { 0.630957f, 1.565451f, 30.0f, -100.0f, 70.0f, 0.0f, 1.0f, 1.0f }},
    {"Electric Guitar #8",   { 0.158489f, 10.0f, 50.0f, 50.0f, 100.0f, -3.0f, 1.0f, 0.0f }},
    {"Electric Guitar #9",   { 2.511886f, 2.040286f, 70.0f, 0.0f, 50.0f, 0.0f, 1.0f, 1.0f }},
    {"Waving String Pad",   { 1.0f, 0.084932f, 100.0f, -90.0f, 50.0f, 0.0f, 0.0f, 1.0f }},
    {"Spacy Cymbal",        { 0.398107f, 0.245064f, 100.0f, 0.0f, 50.0f, 0.0f, 1.0f, 1.0f }},
    {"Bucket on Head",      { 1.584893f, 0.707107f, 0.0f, 90.0f, 100.0f, 0.0f, 1.0f, 0.0f }},
};
extern constexpr int kFactoryPresetsCount = (int)(sizeof(kFactoryPresets) / sizeof(kFactoryPresets[0]));
