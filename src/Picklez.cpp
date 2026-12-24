// Picklez.cpp - Picklez: the green mid-hump overdrive, circuit-modelled, for standalone MPCs.
//
// SPDX-License-Identifier: MIT
//
// The DSP lives in src/od_engine.h (signal flow at the top), the parameter list in src/od_params.h, the programs in
// src/od_map.h. Threads: the MoodRing 0.1.3 way. No host calls, no threads, prepare()/reset() only raise a flag.
// Latency is reported as 0: the resampling filters are allpass pairs (a few samples).

#include "mpc_plugin.h"
#include "gc_preset_report.h"
#include "od_engine.h"
#include "od_map.h"
#include "od_params.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

using namespace pk;

class Picklez : public mpc::Plugin
{
public:
    Picklez() : mpc::Plugin(makeInfo()), engine_(new Engine())
    {
        using namespace mpc;
        auto pot = [&](const char* id, const char* name, int idx) { addParam(floatParam(id, name, 0.0f, 100.0f, kDef[idx], "", 1)); };
        auto sw = [&](const char* id, const char* name, int idx) { addParam(boolParam(id, name, kDef[idx] >= 0.5f)); };
        addParam(floatParam("trim", "Trim", -24.0f, 12.0f, kDef[kTrim], "dB", 1));   // output trim (host may nudge it)
        pot("drive", "Drive", kDrive);           // the pedal's overdrive knob
        pot("tone", "Tone", kTone);
        pot("level", "Level", kLevel);
        sw("engage", "Engage", kEngage);         // footswitch, true bypass
        addParam(choiceParam("voice", "Voice", { kVoiceName[0], kVoiceName[1], kVoiceName[2], kVoiceName[3], kVoiceName[4] }, 0));
        pot("bass", "Bass", kBass);              // the 720 Hz corner: tight .. full
        pot("mids", "Mids", kMids);              // the hump: flatter .. deeper
        pot("blend", "Blend", kBlend);           // clean .. all pedal
        pot("gate", "Gate", kGate);
        pot("bite", "Bite", kBite);              // feedback capacitor and top end
        pot("tight", "Tight", kTight);           // high-pass before the drive
        sw("boost", "Boost", kBoost);            // clean boost after the pedal
        pot("boost_amt", "Boost Amt", kBoostAmt);
        pot("b_howl", "Howl", kBHowl);           // output patched back to the input
        pot("b_starve", "Starve", kBStarve);     // the battery dies: the op-amp's rails close in
        pot("b_finger", "Finger", kBFinger);     // body contact: mains buzz that follows the playing
        pot("b_cold", "Cold Jt", kBCold);        // cold solder joint: drop-outs
        pot("b_ripple", "Ripple", kBRipple);     // a tired power supply
        pot("b_leak", "Leak", kBLeak);           // leaky capacitor: lopsided clipping
        addParam(choiceParam("b_diodes", "Diodes", { "Stock", "Ge", "OneLeg" }, 0));
        sw("b_bend", "Bend", kBend);
        if (numParams() != kNumParams) mpc::log("Picklez: parameter count mismatch");
        addPrograms();
    }

    void prepare(double sampleRate, int) override
    {
        pendingFs_.store(sampleRate > 1000.0 ? sampleRate : 44100.0, std::memory_order_release);
        resetPending_.store(true, std::memory_order_release);
    }

    void reset() override { resetPending_.store(true, std::memory_order_release); }

    void process(mpc::ProcessContext& ctx) override
    {
        const double newFs = pendingFs_.exchange(0.0, std::memory_order_acq_rel);
        if (newFs > 0.0) { engine_->prepare((float)newFs); resetPending_.store(true); }
        float v[kNumParams];
        for (int i = 0; i < kNumParams; ++i) v[i] = param(i).toPlain(getNormalised(i));
        engine_->set(toSettings(v));
        if (resetPending_.exchange(false, std::memory_order_acq_rel)) engine_->reset();
        const float* inL = ctx.inputs[0];
        const float* inR = ctx.numInputs > 1 ? ctx.inputs[1] : ctx.inputs[0];
        float* outL = ctx.outputs[0];
        float* outR = ctx.numOutputs > 1 ? ctx.outputs[1] : ctx.outputs[0];
        engine_->process(inL, inR, outL, outR, ctx.numFrames);
    }

    bool formatValue(int index, float v, std::string& out) override
    {
        char buf[40];
        switch (index)
        {
            case kDrive: case kTone: case kLevel:
            {
                const int mins = (int)std::lround(std::clamp(v, 0.0f, 100.0f) * 6.0f);
                int h = 7 + mins / 60;
                const int m = mins % 60;
                if (h > 12) h -= 12;
                std::snprintf(buf, sizeof buf, "%d:%02d", h, m);
                out = buf; return true;
            }
            case kTrim:
                std::snprintf(buf, sizeof buf, "%+.1f", (double)v); out = buf; return true;      // the host adds "dB"
            case kBass: case kMids: case kBite:
            {
                const int k = (int)std::lround(v - 50.0f);
                if (k == 0) { out = "Stock"; return true; }
                const char* lo = index == kBass ? "Tight" : (index == kMids ? "Flat" : "Soft");
                const char* hi = index == kBass ? "Full" : (index == kMids ? "Hump" : "Bite");
                std::snprintf(buf, sizeof buf, "%s %d", k < 0 ? lo : hi, k < 0 ? -k : k); out = buf; return true;
            }
            case kBlend:
                if (v > 99.5f) { out = "Pedal"; return true; }
                if (v < 0.5f) { out = "Clean"; return true; }
                std::snprintf(buf, sizeof buf, "%d %%", (int)std::lround(v)); out = buf; return true;
            case kBoostAmt:
                std::snprintf(buf, sizeof buf, "+%.1f dB", (double)v * 0.2); out = buf; return true;
            case kTight:
                if (v < 0.5f) { out = "Off"; return true; }
                std::snprintf(buf, sizeof buf, "%d Hz", (int)std::lround(20.0 * std::pow(40.0, v * 0.01))); out = buf; return true;
            case kGate:
            case kBHowl: case kBStarve: case kBFinger: case kBCold: case kBRipple: case kBLeak:
                if (v < 0.5f) { out = "Off"; return true; }
                std::snprintf(buf, sizeof buf, "%d %%", (int)std::lround(v)); out = buf; return true;
            default: break;
        }
        return false;
    }

private:
    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "Picklez";
        i.vendor = "GreasyCratez";
        i.uniqueId = MPC_FOURCC('P', 'k', 'l', 'z');   // == "uid" in plugin.json
        i.version = 1000;
        i.isInstrument = false;
        i.numInputs = 2;
        i.numOutputs = 2;
        i.sendsMidi = false;
        i.wantsMidi = false;
        i.tailSamples = 0;
        return i;
    }

    void addPrograms()
    {
        for (const ProgDef& pd : programs())
        {
            float v[kNumParams];
            programValues(pd, v);
            addProgram(pd.name, std::vector<float>(v, v + kNumParams));
        }
    }

    std::unique_ptr<Engine> engine_;          // the clipper tables are too big for the stack
    std::atomic<double> pendingFs_{ 0.0 };
    std::atomic<bool> resetPending_{ true };
};

GC_PLUGIN_ENTRY(Picklez)
