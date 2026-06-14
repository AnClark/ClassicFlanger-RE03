#ifndef STRUCTURES_H_INCLUDED
#define STRUCTURES_H_INCLUDED

/**
 * @file Structures.h
 * @brief Parameter enumerations, metadata and display conversions for the
 *        Classic Flanger plugin (matching the original's 8 parameters).
 */

#include <cmath>

/**
 * @enum Parameters
 * @brief Unique identifiers for each plugin parameter.
 *
 * Order matches the original plugin's getParamName() switch:
 * Delay, Rate, Depth, Feedback, Mix, Level, Spread, Sync.
 * All parameters are normalized to [0, 1], as in the original VST.
 */
enum Parameters
{
    pParamDelay = 0,       ///< Base delay time (exponential mapping, displayed in ms).
    pParamRate,            ///< LFO rate (exponential mapping, Hz); sync division when Sync is on.
    pParamDepth,           ///< Modulation depth / delay scaling (0..100 %).
    pParamFeedback,        ///< Feedback amount (centered: -100..+100 %).
    pParamMix,             ///< Dry/wet mix (0..100 %, original displays a ratio).
    pParamLevel,           ///< Output level (-24..+6 dB).
    pParamSpread,          ///< Stereo spread of the right-channel tap (0..100 %).
    pParamSync,            ///< Tempo sync switch for the Rate parameter.
    NUM_PARAMS             ///< Total number of parameters (must remain last).
};

/**
 * @struct ParamInfo
 * @brief Static metadata describing one plugin parameter.
 *
 * Holds the display name, unit label, value range, default value and a
 * flag indicating whether the parameter behaves as a switch.
 */
struct ParamInfo
{
    const char *name;       ///< Parameter display name.
    const char *label;      ///< Parameter unit label (e.g. "Hz", "ms").
    float minVal;           ///< Minimum allowed value.
    float maxVal;           ///< Maximum allowed value.
    float defaultVal;       ///< Default value used on initialization.
    int isSwitch;           ///< 0 = continuous parameter, 1 = switch/enum parameter.
};

/**
 * @var paramInfo
 * @brief Static table of metadata for all plugin parameters.
 *
 * The table order matches the @ref Parameters enumeration. It is used by
 * the plugin class to initialize DISTRHO parameter descriptors.
 */
static const ParamInfo paramInfo[NUM_PARAMS] = {
    /* name,       label,  min,    max,    default, switch */
    { "Delay",     "ms",   0.1f,   10.0f,  4.0f,    0 },  ///< pParamDelay   (original GUI: TIME 0.1..10 ms, log)
    { "Rate",      "Hz",   0.05f,  10.0f,  1.2f,    0 },  ///< pParamRate    (original GUI: 0.05..10 Hz, log)
    { "Depth",     "%",    0.0f,   100.0f, 50.0f,   0 },  ///< pParamDepth
    { "Feedback",  "%",   -100.0f, 100.0f, 50.0f,   0 },  ///< pParamFeedback
    { "Mix",       "%",    0.0f,   100.0f, 50.0f,   0 },  ///< pParamMix
    { "Level",     "dB",  -24.0f,  6.0f,   0.0f,    0 },  ///< pParamLevel
    { "Spread",    "",     0.0f,    1.0f,   0.0f,    1 },  ///< pParamSpread  (switch: 0=off, 1=full stereo)
    { "Sync",      "",     0.0f,    1.0f,   0.0f,    1 },  ///< pParamSync
};

#endif // STRUCTURES_H_INCLUDED
