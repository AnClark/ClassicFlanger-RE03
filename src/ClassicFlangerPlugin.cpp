#include "ClassicFlangerPlugin.h"

#include <algorithm>

// ─────────────────────────────────────────────────────────────────────────────
// Classic Flanger plugin class (glue layer around FlangerState)
// ─────────────────────────────────────────────────────────────────────────────

ClassicFlangerPlugin::ClassicFlangerPlugin()
    : DISTRHO::Plugin(NUM_PARAMS, 0, 3)  // 3 states: preset_name, preset_modified, preset_type
{
    // Default parameter values (normalized, matching paramInfo)
    for (uint32_t i = 0; i < NUM_PARAMS; ++i)
        fParams[i] = paramInfo[i].defaultVal;

    // Reset DSP state, then derive coefficients from the initial sample rate.
    fDsp.reset();
    sampleRateChanged(getSampleRate());
}

// ── Parameters ────────────────────────────────────────────────────────
void ClassicFlangerPlugin::initParameter(uint32_t index, Parameter& param)
{
    // All parameters are normalized [0, 1], exactly as the original VST
    // exposes them to the host. Display conversion happens in the UI.
    param.hints = kParameterIsAutomatable;
    param.name = paramInfo[index].name;
    param.symbol = String(paramInfo[index].name).toBasic().toLower();
    param.unit = paramInfo[index].label;
    param.ranges = DISTRHO::ParameterRanges(paramInfo[index].defaultVal,
                                            paramInfo[index].minVal,
                                            paramInfo[index].maxVal);

    if (paramInfo[index].isSwitch)
        param.hints |= kParameterIsBoolean;
}

float ClassicFlangerPlugin::getParameterValue(uint32_t index) const
{
    return fParams[index];
}

void ClassicFlangerPlugin::setParameterValue(uint32_t index, float value)
{
    // The original clamps out-of-range values to [0, 1] in setParameter.
    fParams[index] = std::clamp(value, paramInfo[index].minVal,
                                        paramInfo[index].maxVal);
}

// ── State ──────────────────────────────────────────────────────────────
void ClassicFlangerPlugin::initState(uint32_t index, State& state)
{
    state.hints = kStateIsHostWritable;

    switch (index)
    {
    case 0:
        state.key          = "preset_name";
        state.defaultValue = "";
        state.label        = "Current Preset Name";
        break;
    case 1:
        state.key          = "preset_modified";
        state.defaultValue = "false";
        state.label        = "Preset Modified";
        break;
    case 2:
        state.key          = "preset_type";
        state.defaultValue = "Factory";
        state.label        = "Preset Type";
        break;
    default:
        break;
    }
}

void ClassicFlangerPlugin::setState(const char* /*key*/, const char* /*value*/)
{
    // Preset state is managed by the UI; the DSP side does not need to act on it.
    // DPF will forward state changes to the UI via stateChanged() automatically.
}

// ── Audio processing ──────────────────────────────────────────────────
void ClassicFlangerPlugin::activate()
{
    fDsp.reset();
    fDsp.recalcCoefficients(fSampleRate);
}

void ClassicFlangerPlugin::deactivate()
{
    fDsp.reset();
}

void ClassicFlangerPlugin::sampleRateChanged(double newSampleRate)
{
    fSampleRate = newSampleRate;
    fDsp.recalcCoefficients(fSampleRate);
}

void ClassicFlangerPlugin::run(const float** inputs, float** outputs, uint32_t frames)
{
    // Host tempo/position for the original's Sync mode (original reads the
    // VST TimeInfo with the kVstTempoValid flag when Sync > 0.5).
    TempoInfo tempo;
#if DISTRHO_PLUGIN_WANT_TIMEPOS
    const DISTRHO::TimePosition& tp = getTimePosition();
    if (tp.bbt.valid && tp.bbt.beatsPerMinute > 0.0)
    {
        tempo.valid = true;
        tempo.bpm   = tp.bbt.beatsPerMinute;
        tempo.frame = (double)tp.frame;
    }
#endif

    // Per-block parameter derivation (original FUN_004840f8).
    // fParams are physical (ms/Hz/%/dB) and are consumed directly by the DSP.
    fDsp.updateBlock(fParams, fSampleRate, tempo);

    const float* inL  = inputs[0];
    const float* inR  = inputs[1];
    float* outL = outputs[0];
    float* outR = outputs[1];

    for (uint32_t i = 0; i < frames; ++i)
    {
        float l, r;
        fDsp.processSample(inL[i], inR[i], l, r);
        outL[i] = l;
        outR[i] = r;
    }
}


// ─────────────────────────────────────────────────────────────────────────────
// Entry point
// ─────────────────────────────────────────────────────────────────────────────

START_NAMESPACE_DISTRHO

Plugin* createPlugin()
{
    return new ClassicFlangerPlugin();
}

END_NAMESPACE_DISTRHO
