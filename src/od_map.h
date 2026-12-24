// od_map.h - Picklez: parameter values -> engine settings, and the factory programs. Shared with the tests.
//
// SPDX-License-Identifier: MIT

#pragma once

#include "od_engine.h"
#include "od_params.h"

#include <vector>

namespace pk {

// plain defaults, in parameter order
constexpr float kDef[kNumParams] = {
    0.f,                                        // Trim dB
    50.f, 50.f, 50.f, 1.f,                      // Drive, Tone, Level, Engage
    0.f, 50.f, 50.f, 100.f, 0.f, 50.f, 0.f,     // Voice, Bass, Mids, Blend, Gate, Bite, Tight
    0.f, 40.f,                                  // Boost, Boost Amt
    0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f,     // bends, Diodes, Bend
};

inline Settings toSettings(const float* v)
{
    Settings s;
    s.trim = v[kTrim]; s.drive = v[kDrive]; s.tone = v[kTone]; s.level = v[kLevel];
    s.engage = v[kEngage] >= 0.5f;
    s.voice = (int)(v[kVoice] + 0.5f);
    s.bass = v[kBass]; s.mids = v[kMids]; s.blend = v[kBlend]; s.gate = v[kGate]; s.bite = v[kBite]; s.tight = v[kTight];
    s.boost = v[kBoost] >= 0.5f; s.boostAmt = v[kBoostAmt];
    s.howl = v[kBHowl]; s.starve = v[kBStarve]; s.finger = v[kBFinger]; s.cold = v[kBCold];
    s.ripple = v[kBRipple]; s.leak = v[kBLeak]; s.diodes = (int)(v[kBDiodes] + 0.5f);
    s.bend = v[kBend] >= 0.5f;
    return s;
}

struct KV { int p; float v; };
struct ProgDef { const char* name; std::vector<KV> kv; };

inline const std::vector<ProgDef>& programs()
{
    enum { v79 = 0, v82, vAsym, vLed, vLift };
    static const std::vector<ProgDef> k = {
        { "Init", {} },
        { "Amp Slammer",     { { kDrive, 12 }, { kLevel, 45 }, { kTone, 55 }, { kBoost, 1 }, { kBoostAmt, 15 } } },
        { "Bottle Blues",    { { kDrive, 38 }, { kTone, 46 }, { kVoice, vAsym }, { kMids, 58 }, { kLevel, 51 } } },
        { "Singing Lead",    { { kDrive, 88 }, { kTone, 58 }, { kMids, 66 }, { kLevel, 47 } } },
        { "Night Club Keys", { { kDrive, 30 }, { kTone, 40 }, { kBass, 72 }, { kBlend, 70 }, { kVoice, vLed }, { kLevel, 50 } } },
        { "Drum Room Heat",  { { kDrive, 34 }, { kTone, 66 }, { kBass, 80 }, { kBlend, 55 }, { kMids, 32 }, { kGate, 18 }, { kLevel, 51 } } },
        { "Snare Crack",     { { kDrive, 60 }, { kTone, 72 }, { kTight, 42 }, { kVoice, v82 }, { kBite, 66 }, { kLevel, 48 } } },
        { "Sample Warmer",   { { kDrive, 8 }, { kTone, 44 }, { kBass, 86 }, { kMids, 34 }, { kBite, 36 }, { kVoice, vLed }, { kLevel, 48 } } },
        { "Tight Chug",      { { kDrive, 44 }, { kTone, 60 }, { kBass, 18 }, { kTight, 30 }, { kGate, 30 }, { kVoice, v82 }, { kLevel, 53 } } },
        { "Open Wide",       { { kDrive, 66 }, { kTone, 52 }, { kVoice, vLift }, { kBass, 66 }, { kLevel, 40 } } },
        { "Bass Grit",       { { kDrive, 56 }, { kTone, 38 }, { kBass, 92 }, { kBlend, 48 }, { kMids, 40 }, { kVoice, vAsym }, { kLevel, 46 } } },
        { "Honk Lo-Fi",      { { kDrive, 74 }, { kTone, 30 }, { kMids, 100 }, { kBass, 6 }, { kTight, 58 }, { kBite, 12 }, { kLevel, 52 } } },
        { "Bent: Sour Brine",  { { kBend, 1 }, { kDrive, 70 }, { kBStarve, 62 }, { kBRipple, 35 }, { kLevel, 43 } } },
        { "Bent: Cracked Jar", { { kBend, 1 }, { kDrive, 60 }, { kBCold, 62 }, { kBFinger, 45 }, { kBDiodes, 1 } } },
        { "Bent: Vinegar Howl",{ { kBend, 1 }, { kDrive, 55 }, { kBHowl, 58 }, { kBLeak, 40 }, { kGate, 30 }, { kTone, 40 } } },
        { "Bent: Lid Off",     { { kBend, 1 }, { kDrive, 82 }, { kBDiodes, 2 }, { kBLeak, 70 }, { kBRipple, 20 }, { kLevel, 35 } } },
    };
    return k;
}

inline void programValues(const ProgDef& p, float* v)
{
    for (int i = 0; i < kNumParams; ++i) v[i] = kDef[i];
    for (const KV& x : p.kv) v[x.p] = x.v;
}

}  // namespace pk
