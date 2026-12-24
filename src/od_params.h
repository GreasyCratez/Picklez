// od_params.h - Picklez parameter list.
//
// SPDX-License-Identifier: MIT
//
// PARAMETER ORDER IS FROZEN once released (saved projects, the skin and the Q-Links depend on it). Only ever append.
// Knobs hold 0..100 and are shown in o'clock (7:00 = 0, 12:00 = 50, 5:00 = 100).

#pragma once

namespace pk {

enum P
{
    kTrim,                                         // ours: output trim in dB (the host nudges parameter 0: harmless)
    // --- the pedal face, left to right, then the footswitch -------------------------------------------------------
    kDrive, kTone, kLevel, kEngage,
    // --- the control deck (ours) ------------------------------------------------------------------------------------
    kVoice,                                        // '79 '82 Asym LED Lift
    kBass, kMids, kBlend, kGate, kBite, kTight, kBoost, kBoostAmt,
    // --- BENT --------------------------------------------------------------------------------------------------------
    kBHowl, kBStarve, kBFinger, kBCold, kBRipple, kBLeak, kBDiodes, kBend,
    kNumParams
};

constexpr int kNumVoices = 5;
inline const char* const kVoiceName[kNumVoices] = { "'79", "'82", "Asym", "LED", "Lift" };
constexpr int kNumBendDiodes = 3;                  // Stock, Ge, One Leg (one diode string cut)

}  // namespace pk
