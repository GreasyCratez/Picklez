// od_engine.h - Picklez: a circuit model of the green mid-hump overdrive.
//
// SPDX-License-Identifier: MIT
//
// Signal flow, per channel (volts in the modelled circuit: 1.0 full scale = kVin volts):
//
//   in -> gate key
//      -> TIGHT high-pass (ours) -> input buffer (16 Hz coupling)
//      -> [4x up] -> clipping op-amp, non-inverting:  out = in + vd
//             i  = current through 4.7k + 47 nF to ground driven by the input (the 720 Hz corner)
//             vd = voltage across the feedback:  51k + 500k(log) DRIVE  ||  51 pF  ||  diodes
//          -> op-amp bandwidth -> [4x down]
//      -> 1k / 0.22 uF, 10k bias, active TONE stage (20k pot, 220 ohm + 0.22 uF, 1k feedback)
//      -> MIDS bell, BITE shelf, voice shelf (ours)
//      -> LEVEL pot -> clean BLEND -> BOOST (ours) -> gate -> DC blocker -> TRIM -> safety knee
//
// The feedback node is solved exactly: i + history = G vd + diodes(vd). Its capacitor uses backward Euler (the
// trapezoidal rule rings against the diodes and aliases). The solution is read
// from tables built once at load (a grid over G, because DRIVE and BITE move it), so nothing transcendental runs per
// sample. The voltage that reaches the output is the MEAN of that curve between the last current and this one
// (antiderivative anti-aliasing) on top of the oversampling; the capacitor's own state keeps the exact solution.
// Values: docs/DESIGN.md. Nothing here allocates.

#pragma once

#include "od_params.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace pk {

constexpr float kVin = 0.50f;                  // volts at the input for a full-scale sample
constexpr double kPi = 3.14159265358979323846;
constexpr float kPiF = 3.14159265358979f;
constexpr int kChunk = 32;                     // control rate, samples

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float dbToGain(float v) { return std::pow(10.f, v * 0.05f); }

// ----- the feedback diodes -------------------------------------------------------------------------------------
// forward and reverse strings: current = Is (e^(v / nf) - 1) - Is (e^(-v / nr) - 1); nr <= 0 = no diode that way
struct DiodeSet { double isf, nf, isr, nr; };

enum { kDsSi, kDsAsym, kDsLed, kDsNone, kDsGe, kDsOneLeg, kNumDiodeSets };
inline DiodeSet diodeSet(int k)
{
    static const DiodeSet d[kNumDiodeSets] = {
        { 2.52e-9, 0.0453, 2.52e-9, 0.0453 },       // silicon pair (1N914 class)
        { 2.52e-9, 0.0906, 2.52e-9, 0.0453 },       // two in series one way, one the other
        { 3.0e-18, 0.0500, 3.0e-18, 0.0500 },       // LEDs: about three times the headroom
        { 0.0, 0.0, 0.0, 0.0 },                     // lifted: the op-amp's own rails do the clipping
        { 2.0e-7, 0.0340, 2.0e-7, 0.0340 },         // germanium (BENT)
        { 2.52e-9, 0.0453, 0.0, 0.0 },              // one leg cut (BENT)
    };
    return d[std::clamp(k, 0, (int)kNumDiodeSets - 1)];
}

// ----- the clipper table ------------------------------------------------------------------------------------------
constexpr int kNg = 30;                        // grid over the linear conductance G
constexpr int kNu = 768;                       // points over the warped current u = b / (|b| + kB0)
constexpr float kB0 = 3.0e-5f;                 // amperes: where the table is finest
constexpr float kBmax = 4.0e-3f;
constexpr float kGmin = 4.0e-6f, kGmax = 4.0e-4f;

struct ClipTable
{
    float x[kNg][kNu];
    float F[kNg][kNu];                            // integral of x over the current b, zero in the middle
    float bk[kNu];                                // the current at each table point
    static float umax() { return kBmax / (kBmax + kB0); }

    static double diodeI(const DiodeSet& d, double v, double& di)
    {
        double i = 0; di = 0;
        if (d.nf > 0) { const double e = std::exp(std::min(v / d.nf, 80.0)); i += d.isf * (e - 1); di += d.isf * e / d.nf; }
        if (d.nr > 0) { const double e = std::exp(std::min(-v / d.nr, 80.0)); i -= d.isr * (e - 1); di += d.isr * e / d.nr; }
        return i;
    }

    void build(const DiodeSet& d)
    {
        const double um = umax();
        for (int g = 0; g < kNg; ++g)
        {
            const double G = kGmin * std::pow((double)kGmax / kGmin, (double)g / (kNg - 1));
            for (int k = 0; k < kNu; ++k)
            {
                const double u = -um + 2.0 * um * k / (kNu - 1);
                const double b = kB0 * u / (1.0 - std::fabs(u));
                // solve G v + i(v) = b. Start on the far side of the root; the function is monotonic and convex there
                double v = b / G;
                const double n = b >= 0 ? d.nf : d.nr, is = b >= 0 ? d.isf : d.isr;
                if (n > 0)
                {
                    const double vd = n * std::log(std::fabs(b) / is + 1.0);
                    if (vd < std::fabs(v)) v = b >= 0 ? vd : -vd;
                }
                for (int it = 0; it < 80; ++it)
                {
                    double di; const double i = diodeI(d, v, di);
                    const double step = (G * v + i - b) / (G + di);
                    v -= step;
                    if (std::fabs(step) < 1e-10) break;
                }
                x[g][k] = (float)v;
                bk[k] = (float)b;
            }
            double sum[kNu];
            sum[0] = 0;
            for (int k = 1; k < kNu; ++k) sum[k] = sum[k - 1] + 0.5 * ((double)x[g][k] + x[g][k - 1]) * ((double)bk[k] - bk[k - 1]);
            const double mid = 0.5 * (sum[kNu / 2] + sum[kNu / 2 - 1]);
            for (int k = 0; k < kNu; ++k) F[g][k] = (float)(sum[k] - mid);
        }
    }

    // the mean of one row between two currents (b0, b1), given their table cells and the values v0, v1 there
    float meanRow(int r, float b0, float b1, int i0, int i1, float v0, float v1) const
    {
        const float db = b1 - b0;
        if (i0 == i1 || std::fabs(db) < 1e-12f) return 0.5f * (v0 + v1);
        if (i0 > i1) { std::swap(i0, i1); std::swap(b0, b1); std::swap(v0, v1); }
        const float area = 0.5f * (bk[i0 + 1] - b0) * (v0 + x[r][i0 + 1]) + (F[r][i1] - F[r][i0 + 1])
                         + 0.5f * (b1 - bk[i1]) * (x[r][i1] + v1);
        return area / (b1 - b0);
    }

    // one solve: vd = the value at b (the circuit's state), mean = the curve averaged from the last current to b
    void atMean(float b, float last, int row, float frac, float& vd, float& mean) const
    {
        b = clampf(b, -kBmax, kBmax);
        const float p1 = uPos(b), p0 = uPos(last);
        const int i1 = (int)p1, i0 = (int)p0;
        const float f1 = p1 - (float)i1, f0 = p0 - (float)i0;
        float v[2], m[2];
        for (int n = 0; n < 2; ++n)
        {
            const int r = row + n;
            v[n] = x[r][i1] + f1 * (x[r][i1 + 1] - x[r][i1]);
            const float was = x[r][i0] + f0 * (x[r][i0 + 1] - x[r][i0]);
            m[n] = meanRow(r, last, b, i0, i1, was, v[n]);
        }
        vd = v[0] + frac * (v[1] - v[0]);
        mean = m[0] + frac * (m[1] - m[0]);
    }

    // row and fraction for a conductance (control rate)
    static void gridPos(float G, int& row, float& frac)
    {
        float p = std::log(clampf(G, kGmin, kGmax) / kGmin) / std::log(kGmax / kGmin) * (float)(kNg - 1);
        row = std::min((int)p, kNg - 2);
        frac = p - (float)row;
    }
    // index position for a current b
    static float uPos(float b)
    {
        const float um = kBmax / (kBmax + kB0);
        float p = (b / (std::fabs(b) + kB0) + um) * ((float)(kNu - 1) / (2.f * um));
        return p > 0.f ? (p < (float)kNu - 1.002f ? p : (float)kNu - 1.002f) : 0.f;     // NaN-proof
    }
    float at(float b, int row, float frac) const
    {
        const float p = uPos(b);
        const int i = (int)p;
        const float f = p - (float)i;
        const float a = x[row][i] + f * (x[row][i + 1] - x[row][i]);
        const float c = x[row + 1][i] + f * (x[row + 1][i + 1] - x[row + 1][i]);
        return a + frac * (c - a);
    }
};

struct Tables
{
    ClipTable t[kNumDiodeSets];
    void build() { for (int i = 0; i < kNumDiodeSets; ++i) t[i].build(diodeSet(i)); }
};

// ----- half-band polyphase allpass pairs (elliptic design; the standard closed formulas) -------------------------
template <int N> struct HalfBandCoefs
{
    float c[N];
    void design(double tbw)
    {
        double k = std::tan((1.0 - 2.0 * tbw) * kPi / 4.0);
        k *= k;
        const double kk = std::pow(1.0 - k * k, 0.25);
        const double e = 0.5 * (1.0 - kk) / (1.0 + kk), e4 = e * e * e * e;
        const double q = e * (1.0 + e4 * (2.0 + e4 * (15.0 + 150.0 * e4)));
        const int order = 2 * N + 1;
        for (int i = 0; i < N; ++i)
        {
            const int ci = i + 1;
            double num = 0.0, den = 0.0, sign = 1.0;
            for (int m = 0; m < 12; ++m) { num += sign * std::pow(q, m * (m + 1)) * std::sin((2 * m + 1) * ci * kPi / order); sign = -sign; }
            sign = -1.0;
            for (int m = 1; m < 12; ++m) { den += sign * std::pow(q, m * m) * std::cos(2 * m * ci * kPi / order); sign = -sign; }
            const double ww = num * std::pow(q, 0.25) / (den + 0.5);
            const double ww2 = ww * ww;
            const double x = std::sqrt((1.0 - ww2 * k) * (1.0 - ww2 / k)) / (1.0 + ww2);
            c[i] = (float)((1.0 - x) / (1.0 + x));
        }
    }
};

template <int N> struct HalfBand
{
    float x[N] = {}, y[N] = {};
    void reset() { std::memset(x, 0, sizeof x); std::memset(y, 0, sizeof y); }
    inline float run(const float* c, float in, int first)
    {
        for (int i = first; i < N; i += 2)
        {
            const float out = c[i] * (in - y[i]) + x[i];
            x[i] = in; y[i] = out; in = out;
        }
        return in;
    }
    void up(const float* c, float in, float& a, float& b) { a = run(c, in, 0); b = run(c, in, 1); }
    float down(const float* c, float a, float b) { return 0.5f * (run(c, b, 0) + run(c, a, 1)); }
};

constexpr int kN1 = 8, kN2 = 3;
struct Resampler
{
    HalfBand<kN1> u1, d1;
    HalfBand<kN2> u2, d2;
    void reset() { u1.reset(); d1.reset(); u2.reset(); d2.reset(); }
    void up(const float* c1, const float* c2, float in, float* o, int os)
    {
        if (os == 2) { u1.up(c1, in, o[0], o[1]); return; }
        float a, b;
        u1.up(c1, in, a, b);
        u2.up(c2, a, o[0], o[1]);
        u2.up(c2, b, o[2], o[3]);
    }
    float down(const float* c1, const float* c2, const float* s, int os)
    {
        if (os == 2) return d1.down(c1, s[0], s[1]);
        const float a = d2.down(c2, s[0], s[1]);
        const float b = d2.down(c2, s[2], s[3]);
        return d1.down(c1, a, b);
    }
};

// ----- settings ---------------------------------------------------------------------------------------------------
struct Settings
{
    float trim = 0.f;                                      // dB
    float drive = 50.f, tone = 50.f, level = 50.f;
    bool engage = true;
    int voice = 0;
    float bass = 50.f, mids = 50.f, blend = 100.f, gate = 0.f, bite = 50.f, tight = 0.f;
    bool boost = false;
    float boostAmt = 40.f;
    bool bend = false;
    float howl = 0.f, starve = 0.f, finger = 0.f, cold = 0.f, ripple = 0.f, leak = 0.f;
    int diodes = 0;
};

// the DRIVE pot: 500k with an audio taper (our reading of the taper curve)
inline float driveOhms(float x) { const float a = clampf(x, 0.f, 1.f); return 51e3f + 500e3f * (0.12f * a + 0.88f * a * a * a); }
// the BASS control moves the capacitor under the 4.7k: 16.6 nF (tight) .. 47 nF (stock) .. 470 nF (full)
inline float bassCap(float x) { const float d = x - 0.5f; return 47e-9f * std::pow(2.f, d < 0.f ? d * 3.0f : d * 6.64f); }
// the BITE control moves the feedback capacitor: 470 pF (soft) .. 51 pF (stock) .. 10 pF (open)
inline float biteCap(float x) { const float d = x - 0.5f; return 51e-12f * std::pow(d < 0.f ? 9.2157f : 5.1f, -2.f * d); }
// the TONE pot: a W-like taper, quick at the ends (our reading)
inline float toneTaper(float x)
{
    const float a = clampf(x, 0.f, 1.f);
    const float s = 2.f * a - 1.f;
    return 0.5f + 0.5f * s * (0.45f + 0.55f * s * s);
}

// ----- the tone stage: ideal op-amp, both capacitors trapezoidal -------------------------------------------------
struct ToneStage
{
    float g1 = 0.f, g2 = 0.f, ge = 0.f, k = 0.5f, rp = 0.f, inv = 0.f;
    struct State { float h1 = 0.f, h2 = 0.f; void reset() { h1 = h2 = 0.f; } };
    static constexpr float R1 = 1e3f, R2 = 10e3f, Rf = 1e3f, Rs = 220.f, Pot = 20e3f;
    static constexpr float C1 = 0.22e-6f, C2 = 0.22e-6f;
    void set(float tone, float fs)
    {
        const float p = toneTaper(tone);
        const float ra = std::max(1.f, p * Pot), rb = std::max(1.f, (1.f - p) * Pot);   // wiper to +in, to -in
        g1 = 2.f * C1 * fs; g2 = 2.f * C2 * fs;
        const float gs = 1.f / (Rs + 1.f / g2);
        rp = ra * rb / (ra + rb);
        ge = gs / (1.f + rp * gs);
        k = rb / (ra + rb);
        inv = 1.f / (1.f / R1 + 1.f / R2 + g1 + k * ge);
    }
    float run(State& s, float vs) const
    {
        const float vh = -s.h2 / g2;                             // minus the capacitor's history voltage
        const float vp = (vs / R1 + s.h1 - k * ge * vh) * inv;
        const float i2 = ge * (vp + vh);
        const float vc = vp - (rp + Rs) * i2;
        s.h1 = 2.f * g1 * vp - s.h1;
        s.h2 = 2.f * g2 * vc - s.h2;
        return vp + Rf * (1.f - k) * i2;
    }
};

// trapezoidal state-variable filter (Simper): safe while its settings move
struct Svf
{
    float a1 = 1.f, a2 = 0.f, a3 = 0.f, m0 = 1.f, m1 = 0.f, m2 = 0.f;
    struct State { float ic1 = 0.f, ic2 = 0.f; void reset() { ic1 = ic2 = 0.f; } };
    void coeffs(float g, float kk) { a1 = 1.f / (1.f + g * (g + kk)); a2 = g * a1; a3 = g * a2; }
    void bell(float f, float q, float db, float fs)
    {
        const float A = std::pow(10.f, db / 40.f), kk = 1.f / (q * A);
        coeffs(std::tan(kPiF * f / fs), kk);
        m0 = 1.f; m1 = kk * (A * A - 1.f); m2 = 0.f;
    }
    void highShelf(float f, float db, float fs)
    {
        const float A = std::pow(10.f, db / 40.f), kk = 1.41421356f;
        coeffs(std::tan(kPiF * f / fs) * std::sqrt(A), kk);
        m0 = A * A; m1 = kk * (1.f - A) * A; m2 = 1.f - A * A;
    }
    float run(State& s, float v0) const
    {
        const float v3 = v0 - s.ic2;
        const float v1 = a1 * s.ic1 + a2 * v3;
        const float v2 = s.ic2 + a2 * s.ic1 + a3 * v3;
        s.ic1 = 2.f * v1 - s.ic1;
        s.ic2 = 2.f * v2 - s.ic2;
        return m0 * v0 + m1 * v1 + m2 * v2;
    }
};

struct Rng
{
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed) {}
    float next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float)(s >> 8) * (1.f / 16777216.f); }
};

// ----- the engine -----------------------------------------------------------------------------------------------
class Engine
{
public:
    Engine() : rng_(0x51f7a3u)
    {
        tables_.build();
        c1_.design(0.04);
        c2_.design(0.24);
        prepare(44100.f);
    }

    void prepare(float fs)
    {
        fs_ = fs > 8000.f ? fs : 44100.f;
        os_ = fs_ > 60000.f ? 2 : 4;
        fsOs_ = fs_ * (float)os_;
        dcR_ = 1.f - 2.f * kPiF * 7.f / fs_;
        inHp_ = 1.f - std::exp(-2.f * kPiF * 15.6f / fs_);
        envA_ = 1.f - std::exp(-1.f / (0.0004f * fs_));
        envR_ = 1.f - std::exp(-1.f / (0.060f * fs_));
        reset();
    }

    void reset()
    {
        for (Channel& c : ch_) c.reset();
        first_ = true;
        env_ = 0.f;
        hum_ = 0.f; rippleP_ = 0.f; coldN_ = 0; coldGain_ = 1.f; coldTarget_ = 1.f;
        duck_ = 1.f; fbPos_ = 0;
        rng_ = Rng(0x51f7a3u);
    }

    void set(const Settings& s) { set_ = s; }

    void process(const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        int done = 0;
        while (done < n)
        {
            const int m = std::min(kChunk, n - done);
            chunk(inL + done, inR + done, outL + done, outR + done, m);
            done += m;
        }
    }

    // ---- level calibration, per voice: tone-stage volts back to full scale (set from tests/dsp_test.cpp) ----
    static float voiceTrim(int v)
    {
        static const float k[kNumVoices] = { 1.00f, 0.97f, 0.85f, 0.437f, 0.325f };
        return k[std::clamp(v, 0, kNumVoices - 1)];
    }
    static constexpr float kMakeup = 0.82f;

private:
    struct Smoothed
    {
        float drive, tone, level, bass, mids, blend, gate, bite, tight, boost, trim;
        float howl, starve, finger, cold, ripple, leak;
    };
    struct Ramp
    {
        float v = 0.f, d = 0.f;
        void to(float target, int m) { d = (target - v) / (float)m; }
        float next() { v += d; return v; }
    };
    struct Channel
    {
        Resampler wet, dry;
        float tight1 = 0.f, tight2 = 0.f, inLp = 0.f;
        float vcap = 0.f, icap = 0.f;                 // the 47 nF under the 4.7k
        float vd = 0.f;                               // the feedback capacitor
        float blast = 0.f;                            // the last current into the feedback node (anti-aliasing)
        float gbw = 0.f;
        ToneStage::State tone;
        Svf::State mids, bite, voice;
        float dcX = 0.f, dcY = 0.f;
        float fb[128] = {};
        void resetClip() { vcap = icap = vd = blast = gbw = 0.f; }
        void reset()
        {
            wet.reset(); dry.reset(); resetClip();
            tight1 = tight2 = inLp = 0.f;
            tone.reset(); mids.reset(); bite.reset(); voice.reset();
            dcX = dcY = 0.f;
            std::memset(fb, 0, sizeof fb);
        }
    };

    static float railed(float v, float rail)
    {
        const float e = v / rail, e4 = (e * e) * (e * e);
        return e4 > 0.01f ? v / std::sqrt(std::sqrt(1.f + e4)) : v;
    }

    static int diodesFor(int voice, int bendDiodes)
    {
        if (bendDiodes == 1) return kDsGe;
        if (bendDiodes == 2) return kDsOneLeg;
        static const int k[kNumVoices] = { kDsSi, kDsSi, kDsAsym, kDsLed, kDsNone };
        return k[std::clamp(voice, 0, kNumVoices - 1)];
    }

    void chunk(const float* inL, const float* inR, float* outL, float* outR, int m)
    {
        const Settings& s = set_;
        const bool bend = s.bend;
        const int wantVoice = std::clamp(s.voice, 0, kNumVoices - 1);
        const int wantDiodes = bend ? std::clamp(s.diodes, 0, kNumBendDiodes - 1) : 0;

        Smoothed t;
        t.drive = s.drive * 0.01f; t.tone = s.tone * 0.01f; t.level = s.level * 0.01f;
        t.bass = s.bass * 0.01f; t.mids = s.mids * 0.01f; t.blend = s.blend * 0.01f; t.gate = s.gate * 0.01f;
        t.bite = s.bite * 0.01f; t.tight = s.tight * 0.01f; t.boost = s.boost ? s.boostAmt * 0.01f : 0.f; t.trim = s.trim;
        t.howl = bend ? s.howl * 0.01f : 0.f; t.starve = bend ? s.starve * 0.01f : 0.f;
        t.finger = bend ? s.finger * 0.01f : 0.f; t.cold = bend ? s.cold * 0.01f : 0.f;
        t.ripple = bend ? s.ripple * 0.01f : 0.f; t.leak = bend ? s.leak * 0.01f : 0.f;

        if (first_) { cur_ = t; voice_ = wantVoice; diodes_ = wantDiodes; duck_ = 1.f; }
        const float kk = first_ ? 1.f : 1.f - std::exp(-(float)m / (0.012f * fs_));
        float* c = &cur_.drive;
        const float* tg = &t.drive;
        for (int i = 0; i < (int)(sizeof(Smoothed) / sizeof(float)); ++i)
        {
            c[i] += kk * (tg[i] - c[i]);
            if (std::fabs(tg[i] - c[i]) < 1e-4f) c[i] = tg[i];
        }

        // a circuit swap (voice, diodes) happens behind a short fade so it never clicks
        float duckTo = 1.f;
        if (wantVoice != voice_ || wantDiodes != diodes_)
        {
            if (duck_ <= 0.001f)
            {
                voice_ = wantVoice; diodes_ = wantDiodes;
                for (Channel& ch : ch_) ch.resetClip();
            }
            else duckTo = 0.f;
        }
        const float duckStep = (float)m / (0.006f * fs_);
        const float duckNext = duckTo >= duck_ ? std::min(1.f, duck_ + duckStep) : std::max(0.f, duck_ - duckStep);

        const int ds = diodesFor(voice_, diodes_);
        const ClipTable& tab = tables_.t[ds];
        const float cz = bassCap(cur_.bass), cf = biteCap(cur_.bite), rfb = driveOhms(cur_.drive);
        const float gz = 2.f * cz * fsOs_, gf = cf * fsOs_;
        const float G = 1.f / rfb + gf;
        int row; float frac;
        ClipTable::gridPos(G, row, frac);
        const float invZ = 1.f / (4.7e3f + 1.f / gz);
        const float invGz = 1.f / gz;
        // the op-amp's finite bandwidth (about 3 MHz) bites at high gain
        const float gain = 1.f + rfb / 4.7e3f;
        const float gbwHz = (voice_ == 1 ? 4.2e6f : 3.0e6f) / gain;
        const float gbwK = 1.f - std::exp(-2.f * kPiF * std::min(gbwHz, 0.4f * fsOs_) / fsOs_);
        // the op-amp's rails; BENT starve pulls them in
        const float st = cur_.starve;
        const float rail = 3.5f - 3.25f * st;

        ToneStage ts;
        ts.set(cur_.tone, fs_);
        const float midsDb = (cur_.mids - 0.5f) * 18.f;
        Svf midsF, biteF, voiceF;
        midsF.bell(720.f, 0.55f, midsDb, fs_);
        const float biteDb = (cur_.bite - 0.5f) * (cur_.bite > 0.5f ? 10.f : 8.f);
        biteF.highShelf(3000.f, biteDb, fs_);
        const float voiceDb = voice_ == 1 ? 2.2f : 0.f;
        voiceF.highShelf(2500.f, voiceDb, fs_);

        // LEVEL: an audio-like pot, noon = unity loudness, up to +12 dB
        const float level = 4.f * cur_.level * cur_.level;
        const float makeup = kMakeup * voiceTrim(voice_) * (diodes_ == 1 ? 1.8f : (diodes_ == 2 ? 0.8f : 1.f))
                             * std::pow(10.f, -0.015f * midsDb) * (1.f + 1.2f * st)
                             * std::pow(10.f, -0.4f * std::max(0.f, cur_.bass - 0.5f));       // a fuller bass is not a louder one
        const float boost = dbToGain(20.f * cur_.boost);
        const float trim = dbToGain(cur_.trim);

        const float thr = dbToGain(-64.f + 34.f * cur_.gate);
        const bool gateOn = cur_.gate > 0.f;
        const float tightHz = 20.f * std::pow(40.f, cur_.tight);               // 20 Hz .. 800 Hz
        const bool tightOn = cur_.tight > 0.f;
        const float tightK = 1.f - std::exp(-2.f * kPiF * tightHz / fs_);

        Ramp rl, rg, rt, re, rd, rb;
        if (first_) { levelG_ = level * makeup; boostG_ = boost; trimG_ = trim; engageG_ = s.engage ? 1.f : 0.f; blendG_ = cur_.blend; }
        rl.v = levelG_; rl.to(level * makeup, m); levelG_ = level * makeup;
        rg.v = boostG_; rg.to(boost, m); boostG_ = boost;
        rt.v = trimG_; rt.to(trim, m); trimG_ = trim;
        rb.v = blendG_; rb.to(cur_.blend, m); blendG_ = cur_.blend;
        const float eStep = (float)m / (0.008f * fs_);
        const float eNext = s.engage ? std::min(1.f, engageG_ + eStep) : std::max(0.f, engageG_ - eStep);
        re.v = engageG_; re.to(eNext, m); engageG_ = eNext;
        rd.v = duck_; rd.to(duckNext, m); duck_ = duckNext;

        if (bend)
        {
            if (coldN_ <= 0)
            {
                const bool drop = cur_.cold > 0.f && rng_.next() < cur_.cold * 0.45f;
                coldTarget_ = drop ? 0.08f * rng_.next() : 1.f;
                coldN_ = (int)(fs_ * (drop ? 0.008f + 0.05f * rng_.next() : 0.03f + 0.12f * rng_.next()));
            }
            coldN_ -= m;
            if (cur_.cold <= 0.f) coldTarget_ = 1.f;
        }
        else { coldTarget_ = 1.f; coldGain_ = 1.f; coldN_ = 0; }
        const float coldK = 1.f - std::exp(-1.f / (0.002f * fs_));
        const int fbDelay = 61;

        const bool needDry = blendG_ < 1.f || rb.v < 1.f;
        const float* ins[2] = { inL, inR };
        float* outs[2] = { outL, outR };
        float env = env_;
        const int os = os_;
        for (int i = 0; i < m; ++i)
        {
            float x[2] = { ins[0][i], ins[1][i] };
            const float dryOut[2] = { x[0], x[1] };
            for (int ch = 0; ch < 2; ++ch) if (!(std::fabs(x[ch]) < 100.f)) x[ch] = 0.f;      // NaN / inf guard

            const float key = std::max(std::fabs(x[0]), std::fabs(x[1]));
            env += (key > env ? envA_ : envR_) * (key - env);
            float g = gateOn ? env / thr : 1.f;
            g = g >= 1.f ? 1.f : (g > 0.03f ? g * g * g * g : 0.f);       // no denormals

            const float lev = rl.next(), bst = rg.next(), tr = rt.next(), eng = re.next(), dk = rd.next(), bl = rb.next();

            float humV = 0.f, ripG = 1.f;
            if (bend)
            {
                hum_ += 50.f / fs_; if (hum_ >= 1.f) hum_ -= 1.f;
                rippleP_ += 100.f / fs_; if (rippleP_ >= 1.f) rippleP_ -= 1.f;
                const float h1 = 4.f * (hum_ - 0.5f) * (1.f - std::fabs(2.f * hum_ - 1.f));
                humV = cur_.finger * (0.25f * h1 + 0.12f * (hum_ > 0.5f ? 1.f : -1.f)) * std::min(1.f, env * 14.f);
                ripG = 1.f - cur_.ripple * 0.85f * std::fabs(1.f - 2.f * rippleP_);
                coldGain_ += coldK * (coldTarget_ - coldGain_);
            }

            const float dith = (i & 1) ? 1e-18f : -1e-18f;
            for (int ch = 0; ch < 2; ++ch)
            {
                Channel& q = ch_[ch];
                float in = x[ch];
                if (tightOn)
                {
                    q.tight1 += tightK * (in - q.tight1); in -= q.tight1;
                    q.tight2 += tightK * (in - q.tight2); in -= q.tight2;
                }
                q.inLp += inHp_ * (in - q.inLp + dith);                       // input coupling capacitor
                float v = (in - q.inLp) * kVin + humV * 0.02f;
                if (bend && cur_.howl > 0.f)
                {
                    const float f = q.fb[(fbPos_ - fbDelay) & 127];
                    v += cur_.howl * cur_.howl * 0.20f * f / (1.f + std::fabs(f));
                }

                float up[4], dn[4];
                q.wet.up(c1_.c, c2_.c, v + dith, up, os);
                for (int j = 0; j < os; ++j)
                {
                    const float vin = up[j];
                    // 4.7k + capacitor to ground, driven by the op-amp's inverting input (= the input)
                    const float hz = gz * q.vcap + q.icap;                    // history current of the capacitor
                    const float cur = (vin - hz * invGz) * invZ;
                    const float vc = (cur + hz) * invGz;
                    q.icap = cur; q.vcap = vc;
                    // the same current goes through the feedback: resistor || capacitor || diodes
                    const float hf = gf * q.vd;
                    const float b = cur + hf + (bend ? cur_.leak * 6.0e-6f : 0.f);
                    float vd, mean;
                    tab.atMean(b, q.blast, row, frac, vd, mean);
                    q.blast = clampf(b, -kBmax, kBmax);
                    vd = railed(vd, rail); mean = railed(mean, rail);              // the op-amp cannot swing past its rails
                    q.vd = vd;
                    q.gbw += gbwK * (mean - q.gbw);
                    float y = vin + q.gbw;
                    dn[j] = y;
                }
                float y = q.wet.down(c1_.c, c2_.c, dn, os);

                // tone stage, then our own shaping
                y = ts.run(q.tone, y);
                y = midsF.run(q.mids, y);
                y = biteF.run(q.bite, y);
                y = voiceF.run(q.voice, y);
                y *= lev * ripG * (bend ? coldGain_ : 1.f);
                q.fb[fbPos_ & 127] = y * 3.f;

                y *= bst;                                  // BOOST: after the pedal, before the clean blend

                // BLEND: the clean signal through the same resampling filters, so it stays in step
                if (needDry)
                {
                    float u4[4];
                    q.dry.up(c1_.c, c2_.c, x[ch] + dith, u4, os);
                    const float cl = q.dry.down(c1_.c, c2_.c, u4, os);
                    y = cl + bl * (y - cl);
                }

                y *= g;

                const float o = y - q.dcX + dcR_ * q.dcY;
                q.dcX = y; q.dcY = std::fabs(o) > 1e-15f ? o : 0.f;
                float out = o * tr;
                const float a = std::fabs(out);
                if (a > 0.70f) { const float d = a - 0.70f; out = (out > 0.f ? 1.f : -1.f) * (0.70f + 0.19f * d / (d + 0.19f)); }
                out *= dk;
                if (std::fabs(out) < 1e-20f) out = 0.f;
                if (eng >= 1.f) outs[ch][i] = out;
                else if (eng <= 0.f) outs[ch][i] = dryOut[ch];                      // bypass: the input, bit for bit
                else { const float d = std::fabs(dryOut[ch]) < 100.f ? dryOut[ch] : 0.f; outs[ch][i] = d + eng * (out - d); }
            }
            fbPos_ = (fbPos_ + 1) & 127;
        }
        env_ = env > 1e-12f ? env : 0.f;
        // nothing may idle in the denormal range: flush the states that only decay
        for (Channel& q : ch_)
            for (float* v : { &q.tight1, &q.tight2, &q.inLp, &q.vcap, &q.icap, &q.vd, &q.blast, &q.gbw, &q.tone.h1, &q.tone.h2,
                              &q.mids.ic1, &q.mids.ic2, &q.bite.ic1, &q.bite.ic2, &q.voice.ic1, &q.voice.ic2 })
                if (std::fabs(*v) < 1e-18f) *v = 0.f;
        first_ = false;
    }

    Tables tables_;
    HalfBandCoefs<kN1> c1_;
    HalfBandCoefs<kN2> c2_;
    Channel ch_[2];
    Settings set_;
    Smoothed cur_{};
    bool first_ = true;
    int voice_ = 0, diodes_ = 0, os_ = 4, fbPos_ = 0, coldN_ = 0;
    float fs_ = 44100.f, fsOs_ = 176400.f, dcR_ = 0.999f, inHp_ = 0.002f, envA_ = 0.05f, envR_ = 0.0004f;
    float env_ = 0.f, hum_ = 0.f, rippleP_ = 0.f, coldGain_ = 1.f, coldTarget_ = 1.f, duck_ = 1.f;
    float levelG_ = 1.f, boostG_ = 1.f, trimG_ = 1.f, engageG_ = 1.f, blendG_ = 1.f;
    Rng rng_;
};

}  // namespace pk
