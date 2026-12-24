// Picklez DSP tests: measurements with limits. Run by tools/run_tests.py. SPDX-License-Identifier: MIT
#include "od_engine.h"
#include "od_map.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

using namespace pk;

static int gFail = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++gFail; std::printf("  FAIL "); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static double SR = 44100.0;
static const double PI = 3.14159265358979323846;
typedef std::vector<float> Buf;

struct Out { Buf l, r; };

static std::unique_ptr<Engine> make() { std::unique_ptr<Engine> e(new Engine()); e->prepare((float)SR); return e; }

static Out render(const float* v, const Buf& inL, const Buf* inR = nullptr, int block = 128)
{
    auto e = make();
    e->set(toSettings(v));
    Out o; o.l.resize(inL.size()); o.r.resize(inL.size());
    const Buf& R = inR ? *inR : inL;
    for (size_t p = 0; p < inL.size(); p += block)
    {
        const int n = (int)std::min((size_t)block, inL.size() - p);
        e->process(&inL[p], &R[p], &o.l[p], &o.r[p], n);
    }
    return o;
}

static void defs(float* v) { for (int i = 0; i < kNumParams; ++i) v[i] = kDef[i]; }

static Buf sine(double f, double amp, double sec)
{
    Buf b((size_t)(sec * SR));
    for (size_t i = 0; i < b.size(); ++i) b[i] = (float)(amp * std::sin(2 * PI * f * i / SR));
    return b;
}

// amplitude of one frequency (Blackman-Harris window)
static double tone(const Buf& x, double f, size_t from, size_t len)
{
    double re = 0, im = 0, ws = 0;
    for (size_t i = 0; i < len; ++i)
    {
        const double t = 2 * PI * i / (len - 1);
        const double w = 0.35875 - 0.48829 * std::cos(t) + 0.14128 * std::cos(2 * t) - 0.01168 * std::cos(3 * t);
        re += w * x[from + i] * std::cos(2 * PI * f * i / SR);
        im += w * x[from + i] * std::sin(2 * PI * f * i / SR);
        ws += w;
    }
    return 2.0 * std::sqrt(re * re + im * im) / ws;
}
static double dB(double a) { return 20 * std::log10(a + 1e-12); }
static double rms(const Buf& x, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; ++i) s += (double)x[i] * x[i]; return std::sqrt(s / (b - a)); }
static double peak(const Buf& x) { double p = 0; for (float v : x) p = std::max(p, (double)std::fabs(v)); return p; }

// ---- level: the same two signals and K-weighting as the family's level_check -------------------------------
static Buf pluckSig()
{
    Buf b((size_t)(8 * SR));
    const double notes[4] = { 110.0, 146.83, 164.81, 98.0 };
    for (size_t i = 0; i < b.size(); ++i)
    {
        const double t = i / SR, tn = std::fmod(t, 0.5), f = notes[(int)(t / 0.5) % 4];
        b[i] = (float)(0.5 * std::exp(-tn / 0.12) * (2.0 * std::fmod(tn * f, 1.0) - 1.0));
    }
    return b;
}
static Buf padSig()
{
    Buf b((size_t)(8 * SR));
    const double n[3] = { 220.0, 277.18, 329.63 };
    for (size_t i = 0; i < b.size(); ++i)
    {
        double s = 0;
        for (double f : n) s += 2.0 * std::fmod(i * f / SR, 1.0) - 1.0;
        b[i] = (float)(0.18 * s);
    }
    return b;
}
struct Biquad { double b0, b1, b2, a1, a2, z1 = 0, z2 = 0;
    double run(double x) { double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; } };
static double loud(const Buf& x)
{
    Biquad s1, s2;
    { double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196, K = std::tan(PI * f0 / SR),
             Vh = std::pow(10.0, G / 20.0), Vb = std::pow(Vh, 0.4996667741545416), a0 = 1 + K / Q + K * K;
      s1 = { (Vh + Vb * K / Q + K * K) / a0, 2 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0 }; }
    { double f0 = 38.13547087602444, Q = 0.5003270373238773, K = std::tan(PI * f0 / SR), a0 = 1 + K / Q + K * K;
      s2 = { 1, -2, 1, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0 }; }
    double s = 0; size_t n = 0;
    for (size_t i = 0; i < x.size(); ++i) { const double y = s2.run(s1.run(x[i])); if (i >= (size_t)SR) { s += y * y; ++n; } }
    return 10 * std::log10(s / n + 1e-20);
}
static double gPl = 0, gPd = 0;
static double relLevel(const float* v, const Buf& pl, const Buf& pd, double* pk = nullptr)
{
    const Out a = render(v, pl), b = render(v, pd);
    if (pk) *pk = std::max(peak(a.l), peak(b.l));
    gPl = loud(a.l) - loud(pl); gPd = loud(b.l) - loud(pd);
    return 0.5 * (gPl + gPd);
}

// small-signal response through the whole circuit (-66 dBFS), dB
static double gainAt(const float* v, double f)
{
    const Buf x = sine(f, 0.0005, 0.6);
    return dB(tone(render(v, x).l, f, (size_t)(0.2 * SR), (size_t)(0.4 * SR)) / 0.0005);
}
static double thd(const float* v, double f, double amp, double* h2 = nullptr)
{
    const Out o = render(v, sine(f, amp, 1.0));
    const size_t a = (size_t)SR / 2, n = (size_t)SR / 2;
    const double f0 = tone(o.l, f, a, n);
    double h = 0; for (int k = 2; k <= 12; ++k) { const double m = tone(o.l, f * k, a, n); h += m * m; }
    if (h2) *h2 = dB(tone(o.l, 2 * f, a, n) / f0);
    return 100 * std::sqrt(h) / f0;
}

int main()
{
    const Buf pl = pluckSig(), pd = padSig();
    float v[kNumParams];

    std::printf("== response at Drive 50, small signal (dB)\n");
    const double fr[] = { 82, 200, 400, 720, 1000, 2000, 4000, 8000 };
    double resp[3][8];
    for (int t = 0; t < 3; ++t)
    {
        defs(v); v[kTone] = 50.f * t;
        std::printf("  Tone %3d:", 50 * t);
        for (int i = 0; i < 8; ++i) { resp[t][i] = gainAt(v, fr[i]); std::printf(" %g Hz %.1f |", fr[i], resp[t][i]); }
        std::printf("\n");
    }
    CHECK(resp[2][6] - resp[0][6] > 12, "Tone range at 4 kHz %.1f", resp[2][6] - resp[0][6]);
    {
        defs(v);
        double best = -1e9, bf_ = 0;
        for (double f = 250; f < 2500; f *= 1.04) { const double g = gainAt(v, f); if (g > best) { best = g; bf_ = f; } }
        std::printf("  hump centre at Tone 50: %.0f Hz, %.1f dB; %.1f dB above 100 Hz, %.1f dB above 6 kHz\n",
                    bf_, best, best - gainAt(v, 100), best - gainAt(v, 6000));
        CHECK(bf_ > 500 && bf_ < 1100, "hump at %.0f Hz", bf_);
        CHECK(best - gainAt(v, 100) > 8, "no bass cut");
        double g0, g1;
        v[kDrive] = 0; g0 = gainAt(v, 3000); v[kDrive] = 100; g1 = gainAt(v, 3000);
        // the circuit's gain above the corner: 1 + Rf / 4.7k = 21.5 dB .. 41 dB
        const double a0 = 20 * std::log10(1 + 51e3 / 4.7e3), a1 = 20 * std::log10(1 + 551e3 / 4.7e3);
        std::printf("  Drive 0 -> 100 at 3 kHz: %.1f -> %.1f dB (step %.1f; circuit %.1f..%.1f)\n", g0, g1, g1 - g0, a0, a1);
        CHECK(g1 - g0 > 14 && g1 - g0 < 21, "drive range %.1f", g1 - g0);
    }

    std::printf("== THD of 1 kHz against input level, three Drives (%%)\n");
    for (float dr : { 0.f, 50.f, 100.f })
    {
        defs(v); v[kDrive] = dr;
        std::printf("  Drive %3.0f:", dr);
        for (double db : { -48.0, -36.0, -24.0, -12.0, -6.0 }) std::printf(" %g dBFS %.1f |", db, thd(v, 1000, std::pow(10, db / 20)));
        std::printf("\n");
    }
    {
        defs(v);
        const double soft = thd(v, 1000, std::pow(10, -40 / 20.0)), hard = thd(v, 1000, 0.5);
        const Out a = render(v, sine(1000, 0.5, 1.0)), b = render(v, sine(1000, 0.05, 1.0));
        const double span = dB(tone(a.l, 1000, 22050, 22050) / tone(b.l, 1000, 22050, 22050));
        std::printf("== dynamics at Drive 50: THD %.1f %% soft (-40) against %.1f %% hard (-6); 20 dB in gives %.1f dB out\n", soft, hard, span);
        CHECK(soft < 0.5 * hard, "a soft hit does not clean up");
        CHECK(span > 3 && span < 18, "no compression or too much: %.1f", span);
    }

    std::printf("== voices: level, 2nd harmonic and THD of 1 kHz at -12 dBFS, Drive 50\n");
    {
        double lv[kNumVoices], h2[kNumVoices];
        for (int e = 0; e < kNumVoices; ++e)
        {
            defs(v); v[kVoice] = (float)e;
            double pk;
            lv[e] = relLevel(v, pl, pd, &pk);
            const double t = thd(v, 1000, 0.25, &h2[e]);
            std::printf("  %-4s level %+5.2f dB (pluck %+5.2f pad %+5.2f, peak %.2f)  H2 %6.1f dB  THD %.1f %%  4 kHz %.1f dB\n",
                        kVoiceName[e], lv[e], gPl, gPd, pk, h2[e], t, gainAt(v, 4000));
            CHECK(pk < 0.9, "%s peak %.2f", kVoiceName[e], pk);
        }
        const double lo = *std::min_element(lv, lv + kNumVoices), hi = *std::max_element(lv, lv + kNumVoices);
        std::printf("  voice level spread %.2f dB\n", hi - lo);
        CHECK(hi - lo < 1.5, "voices not level matched");
        CHECK(lv[0] > -2.0 && lv[0] < 2.5, "default level %.2f dB", lv[0]);
        CHECK(h2[2] > h2[0] + 20, "Asym is not asymmetric");
    }

    std::printf("== aliasing, 5 kHz at -6 dBFS, Drive 100, Tone 100, at 44.1 and 48 kHz\n");
    for (double rate : { 44100.0, 48000.0 })
    {
    SR = rate;
    std::printf("  %.0f Hz\n", rate);
    for (int e = 0; e < kNumVoices; ++e)
    {
        defs(v); v[kVoice] = (float)e; v[kDrive] = 100; v[kTone] = 100; v[kLevel] = 32;      // Level low: the output safety knee stays out of it
        const Out o = render(v, sine(5000, 0.5, 1.5));
        const size_t a = (size_t)SR / 2, n = (size_t)SR;
        const double f0 = tone(o.l, 5000, a, n);
        double worst = 0, wf = 0;
        for (double f = 60; f < 20000; f += 7.0)
        {
            if (std::fabs(f - std::round(f / 5000.0) * 5000.0) < 40.0) continue;
            const double m = tone(o.l, f, a, 8192 * 2);
            if (m > worst) { worst = m; wf = f; }
        }
        std::printf("  %-4s worst alias %6.1f dB below the 5 kHz (at %.0f Hz)\n", kVoiceName[e], dB(f0) - dB(worst), wf);
        CHECK(dB(f0) - dB(worst) > 50, "%s aliases at %.0f", kVoiceName[e], rate);
    }
    }
    SR = 44100.0;

    std::printf("== chord intermodulation (A3 + E4), difference tone 110 Hz re the strongest note\n");
    for (float dr : { 0.f, 50.f, 100.f })
    {
        defs(v); v[kDrive] = dr;
        Buf c = sine(220, 0.2, 2.0), d = sine(329.63, 0.2, 2.0);
        for (size_t i = 0; i < c.size(); ++i) c[i] += d[i];
        const Out o = render(v, c);
        const size_t a = (size_t)SR, n = (size_t)SR;
        const double note = std::max(tone(o.l, 220, a, n), tone(o.l, 329.63, a, n));
        std::printf("  Drive %3.0f: 110 Hz %.1f dB, 440-110 %.1f dB, 549.6 Hz %.1f dB\n", dr,
                    dB(tone(o.l, 109.63, a, n) / note), dB(tone(o.l, 329.63 - 0.0 + 110.37, a, n) / note), dB(tone(o.l, 549.63, a, n) / note));
    }

    std::printf("== bypass, silence, noise, DC\n");
    {
        defs(v); v[kEngage] = 0;
        Buf n((size_t)SR); for (size_t i = 0; i < n.size(); ++i) n[i] = (float)(0.7 * std::sin(i * 0.37) * std::sin(i * 0.011));
        const Out o = render(v, n);
        CHECK(std::memcmp(o.l.data(), n.data(), n.size() * sizeof(float)) == 0, "bypass is not bit exact");
        defs(v); v[kDrive] = 100; v[kVoice] = 4; v[kBoost] = 1; v[kBoostAmt] = 100;
        Buf z((size_t)SR, 0.f);
        const double pz = peak(render(v, z).l);
        CHECK(pz < 1e-5, "silence comes out at %g", pz);
        unsigned s0 = 1;
        Buf q((size_t)(2 * SR)); for (float& s : q) { s0 = s0 * 1103515245u + 12345u; s = ((s0 >> 16) / 32768.f - 1.f) * 5.5e-5f; }
        defs(v); v[kDrive] = 100;
        const double nr = dB(rms(render(v, q).l, (size_t)SR, q.size()));
        std::printf("  -90 dBFS noise in -> %.1f dBFS out at Drive 100, Gate 0\n", nr);
        CHECK(nr < -55, "idle noise lifted to %.1f", nr);
        defs(v); v[kVoice] = 2; v[kDrive] = 100;
        const Out od = render(v, pd);
        double dc = 0; for (size_t i = (size_t)SR; i < od.l.size(); ++i) dc += od.l[i];
        dc /= (double)(od.l.size() - (size_t)SR);
        std::printf("  DC (Asym, Drive 100) %.5f\n", dc);
        CHECK(std::fabs(dc) < 0.002, "DC %f", dc);
    }

    std::printf("== Bass, Mids, Bite, Tight, Blend, Gate, Boost, Level do what they say\n");
    {
        defs(v);
        auto rel = [&](double f, double g) { return gainAt(v, f) - gainAt(v, g); };
        v[kBass] = 0; const double t0 = rel(100, 2000); v[kBass] = 100; const double t1 = rel(100, 2000); v[kBass] = 50;
        std::printf("  Bass: 100 Hz re 2 kHz tight %.1f, full %.1f dB\n", t0, t1); CHECK(t1 > t0 + 12, "Bass range");
        v[kMids] = 0; const double m0 = rel(720, 4000); v[kMids] = 100; const double m1 = rel(720, 4000); v[kMids] = 50;
        std::printf("  Mids: 720 Hz re 4 kHz flat %.1f, hump %.1f dB\n", m0, m1); CHECK(m1 > m0 + 9, "Mids range");
        v[kDrive] = 100;
        v[kBite] = 0; const double b0 = rel(6000, 720); v[kBite] = 100; const double b1 = rel(6000, 720); v[kBite] = 50; v[kDrive] = 50;
        std::printf("  Bite: 6 kHz re 720 Hz soft %.1f, open %.1f dB\n", b0, b1); CHECK(b1 > b0 + 10, "Bite range");
        const double h0 = rel(100, 2000); v[kTight] = 60; const double h1 = rel(100, 2000); v[kTight] = 0;
        std::printf("  Tight 60: 100 Hz re 2 kHz %.1f -> %.1f dB\n", h0, h1); CHECK(h1 < h0 - 12, "Tight");
        v[kBlend] = 0;
        const double c1 = gainAt(v, 100), c2 = gainAt(v, 5000);
        std::printf("  Blend 0: 100 Hz %.2f dB, 5 kHz %.2f dB (clean)\n", c1, c2); CHECK(std::fabs(c1) < 0.5 && std::fabs(c2) < 0.5, "Blend 0 is not clean");
        v[kBlend] = 50;
        const double a50 = gainAt(v, 720); v[kBlend] = 100; const double a100 = gainAt(v, 720);
        std::printf("  Blend 50 at 720 Hz %.1f dB (pedal alone %.1f, clean 0)\n", a50, a100); CHECK(a50 > a100 - 8, "clean and wet cancel");
        Buf tail((size_t)(2 * SR));
        for (size_t i = 0; i < tail.size(); ++i) tail[i] = (float)(0.002 * std::sin(2 * PI * 196 * i / SR));
        defs(v);
        const double g0 = rms(render(v, tail).l, (size_t)SR, tail.size());
        v[kGate] = 100; const double g1 = rms(render(v, tail).l, (size_t)SR, tail.size());
        std::printf("  Gate 100 on a -54 dBFS tone: %.1f dB\n", dB(g1 / g0)); CHECK(g1 < 0.05 * g0, "gate weak");
        defs(v);
        const Out b_off = render(v, pl);
        v[kBoost] = 1; v[kBoostAmt] = 100;
        const Out b_on = render(v, pl);
        std::printf("  Boost +20 dB on the pluck: rms %+.1f dB, peak %.2f\n", dB(rms(b_on.l, (size_t)SR, pl.size()) / rms(b_off.l, (size_t)SR, pl.size())), peak(b_on.l));
        CHECK(rms(b_on.l, (size_t)SR, pl.size()) > 3.0 * rms(b_off.l, (size_t)SR, pl.size()) && peak(b_on.l) < 0.9, "boost");
        defs(v); v[kBoostAmt] = 100;
        const Out b_un = render(v, pl);
        CHECK(std::memcmp(b_off.l.data(), b_un.l.data(), b_off.l.size() * 4) == 0, "Boost Amt acts with Boost off");
        v[kBoostAmt] = 40; v[kLevel] = 0;
        CHECK(peak(render(v, pl).l) < 1e-5, "Level 0 is not silent");
    }

    std::printf("== 96 kHz: the same hump\n");
    {
        auto e = make(); e->prepare(96000.f);
        defs(v); e->set(toSettings(v));
        double g[2]; int i = 0;
        for (double f : { 720.0, 4000.0 })
        {
            std::vector<float> x(96000), y(96000), y2(96000);
            for (size_t k = 0; k < x.size(); ++k) x[k] = (float)(0.0005 * std::sin(2 * PI * f * k / 96000.0));
            e->reset();
            for (size_t p = 0; p < x.size(); p += 128) { const int n = (int)std::min((size_t)128, x.size() - p); e->process(&x[p], &x[p], &y[p], &y2[p], n); }
            double s = 0; for (size_t k = 48000; k < y.size(); ++k) s += (double)y[k] * y[k];
            g[i++] = dB(std::sqrt(2 * s / 48000) / 0.0005);
        }
        defs(v);
        std::printf("  96k: 720 Hz %.1f (44.1k %.1f), 4 kHz %.1f (44.1k %.1f)\n", g[0], gainAt(v, 720), g[1], gainAt(v, 4000));
        CHECK(std::fabs(g[0] - gainAt(v, 720)) < 0.7 && std::fabs(g[1] - gainAt(v, 4000)) < 1.5, "rate dependent");
    }
    std::printf("== clicks: Voice, Tone, Drive, Engage moved while playing\n");
    {
        Buf s = sine(220, 0.25, 4.0), ol(s.size()), orr(s.size());
        defs(v);
        auto e = make();
        e->set(toSettings(v));
        for (size_t p = 0; p < s.size(); p += 128)
        {
            const int n = (int)std::min((size_t)128, s.size() - p);
            const int step = (int)(p / 8192);
            v[kVoice] = (float)(step % 5); v[kTone] = (float)((step * 37) % 101); v[kDrive] = (float)((step * 53) % 101);
            v[kEngage] = (step % 7) == 6 ? 0.f : 1.f;
            e->set(toSettings(v));
            e->process(&s[p], &s[p], &ol[p], &orr[p], n);
        }
        double jump = 0; for (size_t i = 100; i < ol.size(); ++i) jump = std::max(jump, (double)std::fabs(ol[i] - ol[i - 1]));
        Buf o2;
        defs(v); v[kDrive] = 100; v[kTone] = 100; v[kVoice] = 4;
        o2 = render(v, s).l;
        double ref = 0; for (size_t i = (size_t)SR; i < o2.size(); ++i) ref = std::max(ref, (double)std::fabs(o2[i] - o2[i - 1]));
        std::printf("  largest step %.3f, a steady bright setting %.3f\n", jump, ref);
        CHECK(jump < std::max(1.6 * ref, 0.12), "a click: %.3f", jump);
    }

    std::printf("== Bend off is bit identical\n");
    {
        defs(v);
        const Out a = render(v, pd);
        for (int i = kBHowl; i <= kBLeak; ++i) v[i] = 100;
        v[kBDiodes] = 2;
        const Out b = render(v, pd);
        CHECK(std::memcmp(a.l.data(), b.l.data(), a.l.size() * 4) == 0, "bends leak with Bend off");
        for (int i = kBHowl; i <= kBDiodes; ++i)
        {
            defs(v); v[kBend] = 1; v[i] = i == kBDiodes ? 1.f : 100.f;
            const Out c = render(v, pd);
            double d = 0; for (size_t k = 0; k < c.l.size(); ++k) d = std::max(d, (double)std::fabs(c.l[k] - a.l[k]));
            CHECK(d > 0.005, "bend %d does nothing", i);
            CHECK(peak(c.l) < 1.0 && std::isfinite(rms(c.l, 0, c.l.size())), "bend %d unbounded", i);
        }
    }

    std::printf("== programs\n");
    for (const ProgDef& p : programs())
    {
        programValues(p, v);
        double pk;
        const double l = relLevel(v, pl, pd, &pk);
        std::printf("  %-20s mean %+5.2f  pluck %+5.2f  pad %+5.2f dB  peak %.2f\n", p.name, l, gPl, gPd, pk);
        CHECK(gPd > -6.5 && gPl < 4.0, "%s pluck %.2f pad %.2f", p.name, gPl, gPd);
        CHECK(l > -5.0 && l < 4.0 && pk < 0.9, "%s level %.2f peak %.2f", p.name, l, pk);
    }

    std::printf("== stress: random settings, random block sizes, stereo, NaN\n");
    {
        auto e = make();
        unsigned r = 7;
        auto rnd = [&] { r ^= r << 13; r ^= r >> 17; r ^= r << 5; return (r >> 8) / 16777216.f; };
        float a[512], b[512], ol[512], orr[512];
        double worst = 0; size_t total = 0, k = 0;
        while (total < (size_t)(30 * SR))
        {
            if (rnd() < 0.3f)
            {
                defs(v);
                v[kTrim] = -24 + 36 * rnd();
                for (int i : { kDrive, kTone, kLevel, kMids, kBass, kGate, kBlend, kBite, kTight, kBoostAmt, kBHowl, kBStarve, kBFinger, kBCold, kBRipple, kBLeak }) v[i] = 100 * rnd();
                v[kVoice] = (float)(int)(rnd() * 4.99f); v[kBDiodes] = (float)(int)(rnd() * 2.99f);
                v[kEngage] = rnd() < 0.85f; v[kBoost] = rnd() < 0.3f; v[kBend] = rnd() < 0.5f;
                e->set(toSettings(v));
            }
            const int n = 1 + (int)(rnd() * 511);
            const float amp = rnd() < 0.05f ? 8.f : rnd();
            for (int i = 0; i < n; ++i, ++k) { a[i] = amp * (rnd() * 2 - 1); b[i] = amp * (float)std::sin(k * 0.02); }
            if (rnd() < 0.01f) a[0] = std::nanf("");
            e->process(a, b, ol, orr, n);
            for (int i = 0; i < n; ++i)
            {
                if (v[kEngage] < 0.5f) continue;
                if (!std::isfinite(ol[i]) || !std::isfinite(orr[i])) { worst = 1e9; }
                else worst = std::max(worst, (double)std::max(std::fabs(ol[i]), std::fabs(orr[i])));
            }
            total += n;
        }
        std::printf("  30 s, largest output while engaged %.2f\n", worst);
        CHECK(worst < 8.5, "stress output %g", worst);      // an engage fade may still carry a hot dry input
    }

    std::printf("== load: building the clipper tables\n");
    {
        const auto t0 = std::chrono::steady_clock::now();
        auto e = make();
        std::printf("  %.0f ms\n", 1000.0 * std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
    }
    std::printf("== CPU (stereo, this PC)\n");
    {
        double worst = 0; const char* wn = "";
        for (const ProgDef& p : programs())
        {
            programValues(p, v);
            double best = 1e9;
            auto e = make();                                   // the clipper tables are built once, at load
            e->set(toSettings(v));
            Buf ol(pd.size()), orr(pd.size());
            // the quickest of 80 slices of 0.1 s: a figure that does not count other programs' time on this PC
            for (int t = 0; t < 80; ++t)
            {
                const size_t at = (size_t)(t % 79) * 4410;
                const auto t0 = std::chrono::steady_clock::now();
                for (size_t q = at; q < at + 4410; q += 126)
                    e->process(&pd[q], &pl[q], &ol[q], &orr[q], (int)std::min((size_t)126, at + 4410 - q));
                best = std::min(best, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
                if (ol[at] > 5.f) std::printf("!");
            }
            const double pc = 100.0 * best / 0.1;
            if (pc > worst) { worst = pc; wn = p.name; }
        }
        std::printf("  worst program %s: %.2f %% of one core\n", wn, worst);
        CHECK(worst < 3.0, "CPU %.2f %%", worst);
    }

    std::printf(gFail ? "\n%d CHECK(S) FAILED\n" : "\nALL CHECKS PASSED\n", gFail);
    return gFail ? 1 : 0;
}
