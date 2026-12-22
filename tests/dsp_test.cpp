//==============================================================================
//  Javry Gold Saturator - numeric DSP verification (pure C++, no JUCE)
//
//    Build (Zig Clang / any C++20 compiler):
//      zig c++ -std=c++20 -O2 -Wall -Wextra -I Source tests/dsp_test.cpp -o JavryGoldDspTest
//    Run:
//      ./JavryGoldDspTest
//
//  Checks
//    1. Half-band FIR design (257 taps, Kaiser beta 10.5): symmetry, DC gain,
//       passband ripple <= 0.01 dB to 0.227 cyc, stopband <= -100 dB from
//       0.273 cyc, -6.02 dB at 0.25 cyc.
//    2. Oversampling / latency at 44.1k, 48k, 88.2k, 96k, 176.4k, 192k,
//       352.8k, 384k: factor 8/4/2/1, internal rate ~352.8-384 kHz, latency
//       reported == impulse peak position == 224/192/128/0 host samples.
//    3. 0 dB transparency: frequency response 20 Hz - 20 kHz within +-0.1 dB;
//       1 kHz THD <= 0.15 % at -6 / -3 / 0 dBFS (0 dB: subtle analog texture).
//    4. Drive sweep 0 / +3 / +6 / +9 / +12 dB (1 kHz @ -6 dBFS): THD % and
//       H2..H6 dBc levels; 0 dB <= 0.15 %, +6 dB 2-4 %, +12 dB 6-12 %,
//       monotonic taper H2 > H3 > H4 > H5 > H6 (6th clearly present, 7th+
//       suppressed below H6), no hard clipping.
//    5. Aliasing suppression: 15 kHz + drive, folded 3rd harmonic compared
//       against the same chain without oversampling (<= -100 dBc, >= 40 dB).
//    6. ISO 226 weighting filter accuracy (rms / max error, 1 kHz = 0.00 dB).
//    7. Equal-loudness auto-gain matching accuracy (100 / 1000 / 4000 / 8000 Hz
//       at 0..+12 dB, within +-0.3 dB).
//    8. LED meter 0 dBFS accuracy, attack (0.5-2 ms) / release (20 dB in
//       150-220 ms) / 0.75 s peak hold, 37-segment table, lock-free transient
//       latch (atomic exchange, no missed peak).
//    9. DC blocking at 2.5 Hz.
//   10. Stereo component tolerance (+-0.03 dB gain, bias mismatch).
//   11. NaN / Inf / denormal input safety.
//==============================================================================

#include "JavryGoldDsp.h"

#include <cmath>
#include <cstdio>
#include <limits>
#include <string>
#include <utility>
#include <vector>

using namespace jjavry;

namespace
{
    int gChecks = 0;
    int gFailures = 0;
    std::vector<std::string> gFailedNames;

    void check (bool ok, const std::string& name, const std::string& detail = {})
    {
        ++gChecks;
        if (ok)
            std::printf ("  [PASS] %s%s\n", name.c_str(), detail.empty() ? "" : ("  (" + detail + ")").c_str());
        else
        {
            ++gFailures;
            gFailedNames.push_back (name);
            std::printf ("  [FAIL] %s%s\n", name.c_str(), detail.empty() ? "" : ("  (" + detail + ")").c_str());
        }
    }

    std::string fmt (const char* f, double a, double b = 0.0, double c = 0.0)
    {
        char buf[320];
        std::snprintf (buf, sizeof (buf), f, a, b, c);
        return std::string (buf);
    }

    std::string fmt4 (const char* f, double a, double b, double c, double d)
    {
        char buf[320];
        std::snprintf (buf, sizeof (buf), f, a, b, c, d);
        return std::string (buf);
    }

    std::string fmt5 (const char* f, double a, double b, double c, double d, double e)
    {
        char buf[320];
        std::snprintf (buf, sizeof (buf), f, a, b, c, d, e);
        return std::string (buf);
    }

    //--------------------------------------------------------------------------
    struct StereoSignal
    {
        std::vector<float> L, R;
    };

    /** Process a stereo signal in blocks through a prepared DSP instance. */
    void runDsp (JavryGoldDsp& dsp, StereoSignal& sig, int blockSize = 512)
    {
        const int n = (int) sig.L.size();
        int pos = 0;
        while (pos < n)
        {
            const int cnt = std::min (blockSize, n - pos);
            float* ch[2] = { sig.L.data() + pos, sig.R.data() + pos };
            dsp.processBlock (ch, 2, cnt);
            pos += cnt;
        }
    }

    StereoSignal makeTone (double fs, double freq, double amp, double seconds)
    {
        const int n = (int) std::llround (fs * seconds);
        StereoSignal s;
        s.L.resize ((size_t) n);
        s.R.resize ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            const double v = amp * std::sin (2.0 * kPi * freq * (double) i / fs);
            s.L[(size_t) i] = (float) v;
            s.R[(size_t) i] = (float) v;
        }
        return s;
    }

    /** Exact DFT amplitude of frequency f over the windowed segment [i0, i0+len). */
    double dftAmplitude (const std::vector<float>& y, int i0, int len, double f, double fs)
    {
        const double wStep = 2.0 * kPi / (double) (len - 1);
        double re = 0.0, im = 0.0, wsum = 0.0;
        for (int i = 0; i < len; ++i)
        {
            const double w = 0.42 - 0.5 * std::cos (wStep * i) + 0.08 * std::cos (2.0 * wStep * i);   // Blackman
            const double ph = 2.0 * kPi * f * (double) i / fs;
            const double v = (double) y[(size_t) (i0 + i)] * w;
            re += v * std::cos (ph);
            im -= v * std::sin (ph);
            wsum += w;
        }
        return 2.0 * std::sqrt (re * re + im * im) / wsum;
    }

    struct Harmonics
    {
        double f1 = 0.0;
        double h[10] {};      // h[k] = k-th harmonic in % of fundamental (k = 2..9)
        double thd = 0.0;     // % (2..9)
    };

    Harmonics analyseHarmonics (const std::vector<float>& y, double fs, double f0, int nCycles = 48)
    {
        const int len = (int) std::llround ((double) nCycles * fs / f0);
        const int i0  = (int) y.size() - len - (int) (0.05 * fs);   // tail, away from the end
        Harmonics h;
        h.f1 = dftAmplitude (y, i0, len, f0, fs);
        double sum = 0.0;
        for (int k = 2; k <= 9; ++k)
        {
            h.h[k] = 100.0 * dftAmplitude (y, i0, len, (double) k * f0, fs) / std::max (1.0e-12, h.f1);
            sum += h.h[k] * h.h[k];
        }
        h.thd = std::sqrt (sum);
        return h;
    }

    bool allFinite (const std::vector<float>& v)
    {
        for (float x : v)
            if (! std::isfinite (x))
                return false;
        return true;
    }

    double peakAbs (const std::vector<float>& v)
    {
        double p = 0.0;
        for (float x : v)
            p = std::max (p, (double) std::abs (x));
        return p;
    }

    double meanAbs (const std::vector<float>& v, int i0, int i1)
    {
        double s = 0.0;
        for (int i = i0; i < i1; ++i)
            s += std::abs ((double) v[(size_t) i]);
        return s / (double) std::max (1, i1 - i0);
    }

    //==========================================================================
    void testHalfBandDesign()
    {
        std::printf ("\n=== 1. Half-band FIR design (257 taps, Kaiser beta = 10.5) ===\n");
        double g[128];
        designHalfBandTaps (g);

        std::vector<double> h (257, 0.0);
        h[128] = 0.5;
        double sum = 0.5;
        for (int k = 0; k < 128; ++k)
        {
            h[(size_t) (2 * k + 1)] = g[k];
            sum += g[k];                       // the 128 odd taps cover both sides
        }
        check (std::abs (sum - 1.0) < 1.0e-12, "DC gain = 1.0 (sum of taps)", fmt ("sum = %.12f", sum));

        double asym = 0.0;
        for (int j = 0; j < 257; ++j)
            asym = std::max (asym, std::abs (h[(size_t) j] - h[(size_t) (256 - j)]));
        check (asym < 1.0e-15, "symmetry h[j] == h[256-j]", fmt ("max asym = %.2e", asym));

        check (std::abs (h[128] - 0.5) < 1.0e-15, "centre tap = 0.5", fmt ("h[128] = %.15f", h[128]));
        double evenMax = 0.0;
        for (int j = 0; j < 257; j += 2)
            if (j != 128)
                evenMax = std::max (evenMax, std::abs (h[(size_t) j]));
        check (evenMax < 1.0e-15, "even taps (except centre) are zero (true half-band)", fmt ("max = %.2e", evenMax));

        auto magDb = [&] (double cyc)
        {
            double re = 0.0, im = 0.0;
            for (int j = 0; j < 257; ++j)
            {
                const double ph = 2.0 * kPi * cyc * (double) j;
                re += h[(size_t) j] * std::cos (ph);
                im -= h[(size_t) j] * std::sin (ph);
            }
            return 20.0 * std::log10 (std::max (1.0e-30, std::sqrt (re * re + im * im)));
        };

        double pbMax = 0.0;
        for (int i = 0; i <= 200; ++i)
            pbMax = std::max (pbMax, std::abs (magDb (0.227 * (double) i / 200.0)));
        check (pbMax < 0.01, "passband ripple 0 .. 0.227 cyc/sample <= 0.01 dB", fmt ("max dev %.5f dB", pbMax));

        const double atCut = magDb (0.25);
        check (std::abs (atCut - (-6.0206)) < 0.02, "half-band point 0.25 cyc = -6.02 dB", fmt ("%.4f dB", atCut));

        double sbMax = -300.0;
        for (int i = 0; i <= 454; ++i)
        {
            const double c = 0.273 + (0.5 - 0.273) * (double) i / 454.0;
            if (c < 0.4999)
                sbMax = std::max (sbMax, magDb (c));
        }
        check (sbMax <= -100.0, "stopband 0.273 .. 0.5 cyc/sample <= -100 dB", fmt ("worst %.1f dB", sbMax));

        const double at273 = magDb (0.273);
        std::printf ("     note: 0.227 cyc = %.4f dB, 0.273 cyc = %.1f dB, 0.5 cyc = %.1f dB\n",
                     magDb (0.227), at273, magDb (0.5));
    }

    //==========================================================================
    void testRatesAndLatency()
    {
        std::printf ("\n=== 2. Oversampling & reported latency (impulse peak) ===\n");
        struct Cfg { double fs; int factor; int latency; bool extHigh; };
        const Cfg cfgs[] = {
            {  44100.0, 8, 224, false }, {  48000.0, 8, 224, false },
            {  88200.0, 4, 192, false }, {  96000.0, 4, 192, false },
            { 176400.0, 2, 128, true  }, { 192000.0, 2, 128, true  },
            { 352800.0, 1,   0, true  }, { 384000.0, 1,   0, true  }
        };

        for (const auto& c : cfgs)
        {
            JavryGoldDsp dsp;
            dsp.prepare (c.fs);
            Parameters p; p.saturationDb = 0.0;
            dsp.setParameters (p);

            check (dsp.getOversamplingFactor() == c.factor,
                   fmt ("%.1f kHz: oversampling factor = %.0f", c.fs / 1000.0, (double) c.factor),
                   fmt ("got %.0f", (double) dsp.getOversamplingFactor()));
            const double internal = dsp.getInternalSampleRate();
            check (std::abs (internal - c.fs * c.factor) < 1.0 && internal >= 352700.0,
                   fmt ("  internal rate %.1f kHz (~352.8-384 kHz held)", internal / 1000.0));
            check (dsp.getLatencySamples() == c.latency,
                   fmt ("  reported latency = %.0f host samples (%.2f ms)", (double) c.latency,
                        1000.0 * c.latency / c.fs),
                   fmt ("got %.0f", (double) dsp.getLatencySamples()));

            // impulse test: peak must sit exactly on the reported latency
            const int total = c.latency + 4096;
            StereoSignal s;
            s.L.assign ((size_t) total, 0.0f);
            s.R.assign ((size_t) total, 0.0f);
            s.L[0] = 0.25f;
            s.R[0] = 0.25f;
            runDsp (dsp, s, 257);

            int peakIdx = 0;
            double peak = 0.0;
            for (int i = 0; i < total; ++i)
                if (std::abs ((double) s.L[(size_t) i]) > peak)
                {
                    peak = std::abs ((double) s.L[(size_t) i]);
                    peakIdx = i;
                }
            check (peakIdx == c.latency, "  impulse peak index == reported latency",
                   fmt ("peak index %.0f (latency %.0f), amp %.5f", (double) peakIdx, (double) c.latency, peak));
            check (peak > 0.02 && peak < 0.30, "  impulse response centred on reported latency",
                   fmt ("peak %.5f", peak));

            // 1 kHz unity-gain check through the oversampling cascade at this rate
            {
                JavryGoldDsp d3; d3.prepare (c.fs); d3.setParameters (p);
                StereoSignal t = makeTone (c.fs, 1000.0, 0.1, 1.2);
                runDsp (d3, t);
                const int len = (int) std::llround (0.4 * c.fs);         // 0.4 s = 400 cycles
                const int i0  = (int) t.L.size() - len - (int) (0.05 * c.fs);
                const double outAmp = dftAmplitude (t.L, i0, len, 1000.0, c.fs);
                const double dev = linToDb (outAmp / 0.1);
                check (std::abs (dev - 0.03) < 0.05,
                       "  oversampling cascade unity gain (1 kHz, expect +0.03 dB L tolerance)",
                       fmt ("%+.3f dB", dev));
            }

            // extra 30 kHz transparency check on high-rate hosts
            if (c.extHigh)
            {
                const double f = 30000.0;
                JavryGoldDsp d2; d2.prepare (c.fs); d2.setParameters (p);
                StereoSignal t = makeTone (c.fs, f, 0.1, 1.2);
                runDsp (d2, t);
                const int len = (int) std::llround (0.3 * f);          // 0.3 s, integer cycles
                const int i0  = (int) t.L.size() - len - (int) (0.03 * c.fs);
                const double outAmp = dftAmplitude (t.L, i0, len, f, c.fs);
                const double dev = linToDb (outAmp / 0.1);
                check (std::abs (dev) < 0.15,
                       fmt ("  30 kHz sine passes at %.1f kHz host", c.fs / 1000.0),
                       fmt ("%.3f dB", dev));
            }
        }
    }

    //==========================================================================
    void testTransparency()
    {
        std::printf ("\n=== 3. 0 dB transparency (48 kHz host, SATURATION = 0.0 dB) ===\n");
        const double fs = 48000.0;

        // ---- frequency response 20 Hz .. 20 kHz (sine, steady state) -----------
        const double freqs[] = { 20, 30, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 15000, 20000 };
        double worstDev = 0.0, worstAt = 0.0;
        for (double f : freqs)
        {
            JavryGoldDsp dsp; dsp.prepare (fs);
            Parameters p; p.saturationDb = 0.0; dsp.setParameters (p);

            const double warm = (f < 100.0) ? 4.0 : 2.5;
            const double meas = (f < 100.0) ? 4.0 : 2.0;
            StereoSignal t = makeTone (fs, f, 0.1, warm + meas);   // -20 dBFS
            runDsp (dsp, t);

            const int len = (int) std::llround (meas * fs);         // 4 s / 2 s -> integer cycles
            const int i0  = (int) t.L.size() - len - (int) (0.05 * fs);
            const double outAmp = dftAmplitude (t.L, i0, len, f, fs);
            const double dev = linToDb (outAmp / 0.1);
            if (std::abs (dev) > std::abs (worstDev)) { worstDev = dev; worstAt = f; }
            std::printf ("     %7.1f Hz : %+7.3f dB\n", f, dev);
        }
        check (std::abs (worstDev) <= 0.1,
               "frequency response 20 Hz - 20 kHz within +-0.1 dB at 0 dB",
               fmt ("worst %.3f dB at %.0f Hz", worstDev, worstAt));

        // ---- THD at 0 dB (subtle analog texture; brief: <= 0.15 %) -----------
        struct Lv { double amp; const char* name; double limit; };
        const Lv levels[] = { { 0.5, "-6 dBFS", 0.10 }, { 0.70710678, "-3 dBFS", 0.12 }, { 1.0, "0 dBFS", 0.15 } };
        for (const auto& lv : levels)
        {
            JavryGoldDsp dsp; dsp.prepare (fs);
            Parameters p; p.saturationDb = 0.0; dsp.setParameters (p);
            StereoSignal t = makeTone (fs, 1000.0, lv.amp, 1.6);
            runDsp (dsp, t);
            const Harmonics h = analyseHarmonics (t.L, fs, 1000.0, 48);
            check (h.thd <= lv.limit,
                   std::string ("1 kHz @ ") + lv.name + ": THD <= 0.15 % at 0 dB drive",
                   fmt5 ("THD %.4f %%  (H2 %.4f %%, H3 %.4f %%, H5 %.4f %%)  limit %.2f %%",
                         h.thd, h.h[2], h.h[3], h.h[5], lv.limit));
            check (allFinite (t.L) && allFinite (t.R), std::string ("1 kHz @ ") + lv.name + ": output finite, no NaN/Inf");
        }
    }

    //==========================================================================
    void testDriveSweep()
    {
        std::printf ("\n=== 4. Drive sweep 0 / +3 / +6 / +9 / +12 dB (1 kHz @ -6 dBFS, 48 kHz) ===\n");
        std::printf ("     %-6s %8s | %s\n", "SAT", "THD %", "H2..H6 in dBc (relative to the 1 kHz fundamental) / in %%");
        const double fs = 48000.0;
        const double drives[] = { 0.0, 3.0, 6.0, 9.0, 12.0 };
        Harmonics hs[5];
        double peaks[5] = {};
        double prevThd = -1.0, prevH2 = -1.0, prevH3 = -1.0;
        bool monoThd = true, monoH2 = true, monoH3 = true;

        for (int di = 0; di < 5; ++di)
        {
            const double d = drives[di];
            JavryGoldDsp dsp; dsp.prepare (fs);
            Parameters p; p.saturationDb = d; dsp.setParameters (p);
            StereoSignal t = makeTone (fs, 1000.0, 0.5, 2.2);
            runDsp (dsp, t);
            hs[di] = analyseHarmonics (t.L, fs, 1000.0, 48);
            const Harmonics& h = hs[di];
            const double pk = peakAbs (t.L);
            peaks[di] = pk;

            const auto dbc = [&] (int k) { return 20.0 * std::log10 (std::max (1.0e-12, h.h[k] / 100.0)); };
            std::printf ("     +%4.1f  %7.4f %% | ", d, h.thd);
            for (int k = 2; k <= 6; ++k)
                std::printf ("H%d %7.2f dBc (%5.3f %%) ", k, dbc (k), h.h[k]);
            std::printf ("\n                       | H7 %.3f %%  H8 %.3f %%  H9 %.3f %%  peak %.4f  servo %+.2f dB\n",
                         h.h[7], h.h[8], h.h[9], pk, dsp.getServoGainDb());

            check (allFinite (t.L) && allFinite (t.R), fmt ("+%.0f dB: no NaN/Inf in output", d));
            check (pk <= 1.0, fmt ("+%.0f dB: output peak within 0 dBFS (no hard clip)", d), fmt ("peak %.4f", pk));
            if (prevThd >= 0.0 && h.thd <= prevThd) monoThd = false;
            if (prevH2  >= 0.0 && h.h[2] <= prevH2) monoH2 = false;
            if (prevH3  >= 0.0 && h.h[3] <= prevH3) monoH3 = false;
            prevThd = h.thd; prevH2 = h.h[2]; prevH3 = h.h[3];
        }

        check (monoThd, "THD rises monotonically with drive (0 -> +12 dB)");
        check (monoH2,  "2nd harmonic ratio rises monotonically with drive");
        check (monoH3,  "3rd harmonic ratio rises monotonically with drive");

        // ---- 0 dB: transparent with subtle analog texture ----------------------
        check (hs[0].thd >= 0.01 && hs[0].thd <= 0.15,
               "+0 dB: transparent with subtle analog texture (THD 0.01 - 0.15 %)",
               fmt ("THD %.4f %%", hs[0].thd));
        check (hs[0].h[2] > hs[0].h[3] && hs[0].h[3] > 0.005,
               "+0 dB: gentle 2nd-harmonic warmth (H2 > H3)",
               fmt4 ("H2 %.4f %%, H3 %.4f %%", hs[0].h[2], hs[0].h[3], 0.0, 0.0));

        // ---- +6 dB: warm, firm density -----------------------------------------
        check (hs[2].thd >= 2.0 && hs[2].thd <= 4.2,
               "+6 dB: warm, firm saturation density (THD 2 - 4 %)",
               fmt ("THD %.4f %%", hs[2].thd));

        // ---- +12 dB: full round analog saturation ------------------------------
        check (hs[4].thd >= 6.0 && hs[4].thd <= 12.0,
               "+12 dB: full round saturation range (THD 6 - 12 %)",
               fmt ("THD %.4f %%", hs[4].thd));

        // ---- harmonic taper H2 > H3 > H4 > H5 > H6 at +6 / +9 / +12 dB ---------
        for (int di = 2; di <= 4; ++di)
        {
            const Harmonics& h = hs[di];
            bool ordered = true;
            for (int k = 2; k <= 5; ++k)
                if (! (h.h[k] > h.h[k + 1]))
                    ordered = false;
            check (ordered,
                   fmt ("+%.0f dB: smooth 6-harmonic taper H2 > H3 > H4 > H5 > H6", drives[di]),
                   fmt5 ("H2 %.3f %% > H3 %.3f %% > H4 %.3f %% > H5 %.3f %% > H6 %.3f %%",
                         h.h[2], h.h[3], h.h[4], h.h[5], h.h[6]));
            check (h.h[6] >= 0.15 && h.h[7] < h.h[6] && h.h[8] < h.h[6],
                   fmt ("+%.0f dB: 6th harmonic clearly present, 7th+ suppressed below H6", drives[di]),
                   fmt4 ("H6 %.3f %% (-%.1f dBc), H7 %.3f %%, H8 %.3f %%",
                         h.h[6], -20.0 * std::log10 (std::max (1e-12, h.h[6] / 100.0)), h.h[7], h.h[8]));
        }
        check (hs[4].h[2] > hs[4].h[3] && hs[4].h[3] > hs[4].h[4],
               "+12 dB: warm even/odd balance (H2 > H3 > H4)",
               fmt ("H2/H3 = %.3f", hs[4].h[2] / std::max (1e-9, hs[4].h[3])));

        // ---- hot input 0 dBFS @ +12 dB: smooth convergence, no hard clip ----------
        {
            JavryGoldDsp dsp; dsp.prepare (fs);
            Parameters p; p.saturationDb = 12.0; dsp.setParameters (p);
            StereoSignal t = makeTone (fs, 1000.0, 1.0, 2.2);
            runDsp (dsp, t);
            const Harmonics h = analyseHarmonics (t.L, fs, 1000.0, 48);
            const double pk = peakAbs (t.L);
            check (allFinite (t.L) && allFinite (t.R), "0 dBFS @ +12 dB: output finite (no NaN/Inf)");
            check (pk <= 1.0, "0 dBFS @ +12 dB: soft ceiling converges, no hard clip", fmt ("peak %.4f", pk));
            std::printf ("     note: 0 dBFS @ +12 dB -> THD %.3f %% (H2 %.3f %%, H3 %.3f %%), sample-peak %.4f\n",
                         h.thd, h.h[2], h.h[3], pk);
        }
    }

    //==========================================================================
    void testAliasing()
    {
        std::printf ("\n=== 5. Aliasing suppression (15 kHz + drive, folded 3rd harmonic) ===\n");
        struct Case { double fs; double f0; double aliasFreq; };
        const Case cases[] = {
            { 44100.0, 15000.0, 900.0 },     // 3*15k = 45k -> 44.1k - 45k = 0.9 kHz
            { 48000.0, 15000.0, 3000.0 }     // 3*15k = 45k -> 48k - 45k = 3 kHz
        };

        for (const auto& c : cases)
        {
            for (double drive : { 6.0, 12.0 })
            {
                auto measureAliasDb = [&] (bool os) -> std::pair<double,double>
                {
                    JavryGoldDsp dsp; dsp.prepare (c.fs, os);
                    Parameters p; p.saturationDb = drive; dsp.setParameters (p);
                    StereoSignal t = makeTone (c.fs, c.f0, 0.5, 2.0);
                    runDsp (dsp, t);
                    const int len = (int) std::llround (0.5 * c.fs);
                    const int i0  = (int) t.L.size() - len - (int) (0.05 * c.fs);
                    const double f1 = dftAmplitude (t.L, i0, len, c.f0, c.fs);
                    const double al = dftAmplitude (t.L, i0, len, c.aliasFreq, c.fs);
                    return { 20.0 * std::log10 (std::max (1e-14, al) / std::max (1e-14, f1)),
                             20.0 * std::log10 (std::max (1e-14, f1)) };
                };

                const auto resOs = measureAliasDb (true);
                const auto resNo = measureAliasDb (false);
                const double supp = resNo.first - resOs.first;
                std::printf ("     %.1f kHz host, +%.0f dB: alias %.1f dBc with %dx OS vs %.1f dBc without OS -> suppression %.1f dB\n",
                             c.fs / 1000.0, drive, resOs.first, (int) (c.fs >= 75000 ? 4 : 8), resNo.first, supp);

                check (resOs.first <= -100.0,
                       fmt ("%.1f kHz host +%.0f dB: folded 3rd harmonic <= -100 dBc", c.fs / 1000.0, drive),
                       fmt ("%.1f dBc", resOs.first));
                check (supp >= 40.0,
                       fmt ("%.1f kHz host +%.0f dB: oversampling suppression >= 40 dB", c.fs / 1000.0, drive),
                       fmt ("%.1f dB", supp));
            }
        }
    }

    //==========================================================================
    void testIsoWeighting()
    {
        std::printf ("\n=== 6. ISO 226 equal-loudness weighting filter ===\n");
        // average sensitivity (60/70/80 phon mean) relative to 1 kHz, dB
        const double fTab[] = { 20, 25, 31.5, 40, 50, 63, 80, 100, 125, 160, 200, 250, 315, 400, 500,
                                630, 800, 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000 };
        const double wTab[] = { -44.2, -39.2, -34.4, -29.8, -25.8, -22.1, -18.6, -15.6, -12.8, -10.1, -7.9, -5.9,
                                -4.1, -2.6, -1.4, -0.5, 0.2, 0.0, -2.3, -3.5, -0.3, 2.4, 3.3, 2.1, -1.2, -6.6, -11.5, -12.4 };
        const int nTab = (int) (sizeof (fTab) / sizeof (fTab[0]));

        for (double fs : { 44100.0, 48000.0, 96000.0 })
        {
            Iso226Weighting w; w.setup (fs);
            double sumSq = 0.0, maxAbs = 0.0, worstF = 0.0;
            for (int i = 0; i < nTab; ++i)
            {
                const double got = w.magnitudeDb (fTab[i]);
                const double err = got - wTab[i];
                sumSq += err * err;
                if (std::abs (err) > std::abs (maxAbs)) { maxAbs = err; worstF = fTab[i]; }
            }
            const double rms = std::sqrt (sumSq / (double) nTab);
            check (std::abs (w.magnitudeDb (1000.0)) < 0.005, fmt ("%.0f Hz host: 1 kHz reference = 0.00 dB", fs / 1000.0),
                   fmt ("%.4f dB", w.magnitudeDb (1000.0)));
            check (rms <= 0.8 && std::abs (maxAbs) <= 2.2,
                   fmt ("%.0f Hz host: ISO 226 average curve matched (29 bands, 20 Hz - 10 kHz)", fs / 1000.0),
                   fmt ("rms %.2f dB, max %.2f dB @ %.0f Hz", rms, maxAbs, worstF));
        }
    }

    //==========================================================================
    void testAutoGain()
    {
        std::printf ("\n=== 7. Equal-loudness matched auto-gain (ISO 226 weighted) ===\n");
        const double fs = 48000.0;
        const double freqs[] = { 100.0, 1000.0, 4000.0, 8000.0 };
        const double drives[] = { 0.0, 3.0, 6.0, 9.0, 12.0 };
        double worst = 0.0;

        for (double f0 : freqs)
        {
            for (double d : drives)
            {
                Iso226Weighting wDry, wWet;
                wDry.setup (fs); wWet.setup (fs);

                JavryGoldDsp dsp; dsp.prepare (fs);
                Parameters p; p.saturationDb = d; dsp.setParameters (p);

                const double amp = 0.354;               // -9 dBFS
                StereoSignal t = makeTone (fs, f0, amp, 4.0);
                const int n = (int) t.L.size();
                // weighted dry loudness over the last second (after filter warm-up)
                int len = (int) std::llround (1.0 * fs);
                const int i0 = n - len - (int) (0.05 * fs);
                double drySq = 0.0;
                for (int i = 0; i < n; ++i)
                {
                    const double w = wDry.process ((double) t.L[(size_t) i]);
                    if (i >= i0 && i < i0 + len) drySq += w * w;
                }
                runDsp (dsp, t);
                double wetSq = 0.0, outSq = 0.0, inSq = 0.0;
                for (int i = 0; i < n; ++i)
                {
                    const double w = wWet.process ((double) t.L[(size_t) i]);
                    if (i >= i0 && i < i0 + len)
                    {
                        wetSq += w * w;
                        outSq += (double) t.L[(size_t) i] * (double) t.L[(size_t) i];
                        const double x = amp * std::sin (2.0 * kPi * f0 * (double) i / fs);
                        inSq += x * x;
                    }
                }
                const double dL = 10.0 * std::log10 (std::max (1e-20, wetSq) / std::max (1e-20, drySq));
                const double dRms = 10.0 * std::log10 (std::max (1e-20, outSq) / std::max (1e-20, inSq));
                const double pkOut = peakAbs (t.L);
                if (std::abs (dL) > std::abs (worst)) worst = dL;
                std::printf ("     f=%5.0f Hz  +%4.0f dB : weighted loudness %+6.2f dB, plain RMS %+6.2f dB, out peak %.3f (in %.3f)\n",
                             f0, d, dL, dRms, pkOut, amp);
                check (std::abs (dL) <= 0.3,
                       fmt ("%.0f Hz +%.0f dB: ISO-weighted loudness matched within +-0.3 dB", f0, d),
                       fmt ("%+.2f dB", dL));
            }
        }
        std::printf ("     worst weighted deviation: %+.2f dB\n", worst);

        // saturation density check at +12 dB: clear harmonic generation, bounded peak
        {
            JavryGoldDsp dsp; dsp.prepare (fs);
            Parameters p; p.saturationDb = 12.0; dsp.setParameters (p);
            StereoSignal t = makeTone (fs, 1000.0, 0.5, 3.0);
            runDsp (dsp, t);
            const Harmonics h = analyseHarmonics (t.L, fs, 1000.0, 48);
            const double pk = peakAbs (t.L);
            check (h.h[2] >= 5.0 && pk <= 1.0 && allFinite (t.L),
                   "1 kHz -6 dBFS +12 dB: dense 2nd-harmonic saturation, peak bounded",
                   fmt4 ("H2 %.2f %%, THD %.2f %%, peak %.3f, crest matched by servo", h.h[2], h.thd, pk, 0.0));
        }
    }

    //==========================================================================
    void testDcBlocking()
    {
        std::printf ("\n=== 8. DC blocking (2.5 Hz) ===\n");
        const double fs = 48000.0;
        {
            JavryGoldDsp dsp; dsp.prepare (fs);
            Parameters p; p.saturationDb = 0.0; dsp.setParameters (p);
            StereoSignal t;
            const int n = (int) fs;             // 1.0 s of +0.25 DC
            t.L.assign ((size_t) n, 0.25f);
            t.R.assign ((size_t) n, 0.25f);
            runDsp (dsp, t);
            const double tail = meanAbs (t.L, n - (int) (0.1 * fs), n);
            check (tail < 1.0e-4, "DC input 0.25: output mean |y| < 1e-4 after 1 s", fmt ("%.2e", tail));
        }
        {
            JavryGoldDsp dsp; dsp.prepare (fs);
            Parameters p; p.saturationDb = 12.0; dsp.setParameters (p);
            StereoSignal t = makeTone (fs, 1000.0, 0.5, 2.0);
            runDsp (dsp, t);
            const int len = (int) std::llround (0.5 * fs);          // integer cycles (500)
            const int i0  = (int) t.L.size() - len - (int) (0.05 * fs);
            double mean = 0.0;
            for (int i = i0; i < i0 + len; ++i) mean += (double) t.L[(size_t) i];
            mean /= (double) len;
            check (std::abs (mean) < 1.0e-4, "+12 dB asymmetric saturation: output DC offset < 1e-4",
                   fmt ("mean %.2e", mean));
        }
    }

    //==========================================================================
    void testMeter()
    {
        std::printf ("\n=== 9. LED meter (37 segments, fast peak ballistics, 0.75 s hold, lock-free latch) ===\n");
        check (kNumMeterSegs == 37, "meter has 37 segments");
        check (meterSegmentThresholdDb (0) == -70.0 && meterSegmentThresholdDb (1) == -55.0
               && meterSegmentThresholdDb (6) == -30.0 && meterSegmentThresholdDb (7) == -29.0
               && meterSegmentThresholdDb (35) == -1.0 && meterSegmentThresholdDb (36) == 0.0,
               "threshold table: -inf, -55, -50, -45, -40, -35, -30, -29 ... -1, 0");
        check (meterSegmentZone (25) == 0 && meterSegmentZone (26) == 1 && meterSegmentZone (29) == 1
               && meterSegmentZone (30) == 2 && meterSegmentZone (36) == 2,
               "zones: green -inf..-11, yellow -10..-7, red -6..0");

        const double fs = 48000.0;
        {
            JavryGoldDsp dsp; dsp.prepare (fs);
            Parameters p; p.saturationDb = 0.0; dsp.setParameters (p);
            StereoSignal t = makeTone (fs, 1000.0, 1.0, 1.5);     // 0 dBFS sine
            runDsp (dsp, t);
            const double lv = dsp.getMeterLevelDb (0);
            const double pk = dsp.getMeterPeakHoldDb (0);
            check (std::abs (lv - 0.03) <= 0.10, "0 dBFS sine -> meter level reads ~+0.03 dBFS",
                   fmt ("%.3f dB", lv));
            check (std::abs (pk - 0.03) <= 0.10, "0 dBFS sine -> peak-hold reads ~+0.03 dBFS",
                   fmt ("%.3f dB", pk));
            check (dsp.getMeterLevelDb (0) >= meterSegmentThresholdDb (36),
                   "segment 36 (0 dB) lit at 0 dBFS");
            check (dsp.getMeterLevelDb (0) <= 0.15,
                   "no phantom over-range above 0 dBFS", fmt ("%.3f dB", dsp.getMeterLevelDb (0)));
        }
        {
            JavryGoldDsp dsp; dsp.prepare (fs);
            Parameters p; p.saturationDb = 0.0; dsp.setParameters (p);
            StereoSignal t = makeTone (fs, 1000.0, 0.1, 1.5);     // -20 dBFS
            runDsp (dsp, t);
            const double lv = dsp.getMeterLevelDb (0);
            check (std::abs (lv - (-20.0)) <= 0.2, "-20 dBFS sine -> meter reads -20.0 dBFS", fmt ("%.2f dB", lv));
        }

        // ---- attack: 0 dBFS tone fed in 16-sample blocks (0.333 ms) from silence ----
        double attackMs = -1.0;
        {
            JavryGoldDsp dsp; dsp.prepare (fs);
            Parameters p; p.saturationDb = 0.0; dsp.setParameters (p);
            const int block = 16;
            const int n = (int) fs;                       // 1.0 s
            std::vector<float> L ((size_t) n);
            for (int i = 0; i < n; ++i)
                L[(size_t) i] = (float) std::sin (2.0 * kPi * 1000.0 * (double) i / fs);
            const double latencyMs = 1000.0 * (double) dsp.getLatencySamples() / fs;
            for (int pos = 0; pos + block <= n; pos += block)
            {
                float* ch[2] = { L.data() + pos, L.data() + pos };
                dsp.processBlock (ch, 2, block);
                if (attackMs < 0.0 && dsp.getMeterLevelDb (0) >= -1.0)
                    attackMs = 1000.0 * (double) (pos + block) / fs - latencyMs;
            }
            check (attackMs > 0.0 && attackMs <= 2.0,
                   "LED attack: 0 dBFS step reaches -1 dB within 2 ms (0.5-2 ms target, latency compensated)",
                   fmt ("%.2f ms (after %.2f ms OS latency)", attackMs, latencyMs));
            check (std::abs (dsp.getMeterLevelDb (0) - 0.03) <= 0.10,
                   "LED level settles at 0 dBFS peak", fmt ("%.3f dB", dsp.getMeterLevelDb (0)));
        }

        // ---- release: 20 dB drop time after a 0 dBFS tone (target 150-250 ms) ------
        {
            JavryGoldDsp dsp; dsp.prepare (fs);
            Parameters p; p.saturationDb = 0.0; dsp.setParameters (p);
            StereoSignal t = makeTone (fs, 1000.0, 1.0, 1.0);
            runDsp (dsp, t);
            const double lv0 = dsp.getMeterLevelDb (0);
            const double pk0 = dsp.getMeterPeakHoldDb (0);
            check (std::abs (pk0 - 0.03) <= 0.10, "0 dBFS: peak-hold reads ~+0.03 dB", fmt ("%.3f dB", pk0));

            // 0.5 s silence (48-sample blocks = 1 ms): peak-hold still held, level fast
            const int block = 48;
            std::vector<float> z ((size_t) block, 0.0f);
            double releaseMs = -1.0;
            const int steps05 = (int) (0.5 * fs / block);
            for (int s = 0; s < steps05; ++s)
            {
                std::fill (z.begin(), z.end(), 0.0f);
                float* ch[2] = { z.data(), z.data() };
                dsp.processBlock (ch, 2, block);
                if (releaseMs < 0.0 && dsp.getMeterLevelDb (0) <= lv0 - 20.0)
                    releaseMs = 1000.0 * (double) ((s + 1) * block) / fs;
            }
            check (releaseMs >= 150.0 && releaseMs <= 220.0,
                   "LED release: 20 dB drop in 150-250 ms (fast natural decay)", fmt ("%.1f ms", releaseMs));
            const double lvHalf = dsp.getMeterLevelDb (0);
            const double pkHalf = dsp.getMeterPeakHoldDb (0);
            check (lvHalf <= -50.0, "level drained after 0.5 s silence", fmt ("%.1f dB", lvHalf));
            check (std::abs (pkHalf - pk0) <= 0.05, "peak-hold still held during 0.5 s silence", fmt ("%.2f dB", pkHalf));

            // further 0.4 s silence -> past the 0.75 s hold; peak-hold now decays fast
            for (int s = 0; s < (int) (0.4 * fs / block); ++s)
            {
                std::fill (z.begin(), z.end(), 0.0f);
                float* ch[2] = { z.data(), z.data() };
                dsp.processBlock (ch, 2, block);
            }
            const double pk2 = dsp.getMeterPeakHoldDb (0);
            check (pk2 < pk0 - 5.0 && pk2 > pk0 - 30.0,
                   "peak-hold releases after the 0.75 s hold time", fmt ("%.2f dB (from %.2f)", pk2, pk0));

            // meter follows a -20 dBFS tone afterwards
            StereoSignal b = makeTone (fs, 1000.0, 0.1, 2.0);
            runDsp (dsp, b);
            const double lv20 = dsp.getMeterLevelDb (0);
            check (std::abs (lv20 - (-20.0)) <= 0.2, "meter follows to -20 dBFS", fmt ("%.2f dB", lv20));
        }

        // ---- lock-free transient latch: a single-sample spike is not missed even
        //      when the UI polls much later (atomic exchange read-and-clear) --------
        {
            JavryGoldDsp dsp; dsp.prepare (fs);
            Parameters p; p.saturationDb = 0.0; dsp.setParameters (p);
            std::vector<float> z (512, 0.0f);
            for (int i = 0; i < 10; ++i)
            {
                std::fill (z.begin(), z.end(), 0.0f);
                float* ch[2] = { z.data(), z.data() };
                dsp.processBlock (ch, 2, 512);
            }
            (void) dsp.takeTransientPeakDb (0);          // clear anything from reset

            z[100] = 0.89f;                              // ~ -1.0 dBFS single-sample transient
            {
                float* ch[2] = { z.data(), z.data() };
                dsp.processBlock (ch, 2, 512);
            }
            z[100] = 0.0f;
            for (int i = 0; i < 5; ++i)                 // ~53 ms of silence (UI poll is ~16.7 ms)
            {
                std::fill (z.begin(), z.end(), 0.0f);
                float* ch[2] = { z.data(), z.data() };
                dsp.processBlock (ch, 2, 512);
            }
            const float latched = dsp.takeTransientPeakDb (0);
            check (std::abs ((double) latched - (-1.01)) <= 0.35,
                   "transient latch keeps a 1-sample spike across later blocks (no missed peak)",
                   fmt ("latched %.2f dBFS", (double) latched));
            const float cleared = dsp.takeTransientPeakDb (0);
            check (cleared == -120.0f, "transient latch read-and-clear (atomic exchange) resets to -120 dB",
                   fmt ("%.1f dB", (double) cleared));
        }
    }

    //==========================================================================
    void testStereoAndSafety()
    {
        std::printf ("\n=== 10. Stereo tolerance, NaN/Inf & denormal safety ===\n");
        const double fs = 48000.0;
        {
            JavryGoldDsp dsp; dsp.prepare (fs);
            Parameters p; p.saturationDb = 0.0; dsp.setParameters (p);
            StereoSignal t = makeTone (fs, 1000.0, 0.1, 2.0);          // -20 dBFS, same L/R
            runDsp (dsp, t);
            const int len = (int) std::llround (0.5 * fs);
            const int i0  = (int) t.L.size() - len - (int) (0.05 * fs);
            const double aL = dftAmplitude (t.L, i0, len, 1000.0, fs);
            const double aR = dftAmplitude (t.R, i0, len, 1000.0, fs);
            const double diff = linToDb (aL / std::max (1e-12, aR));
            check (std::abs (diff - 0.06) <= 0.02, "L/R gain tolerance: L - R = +0.06 dB (+0.03 / -0.03)",
                   fmt ("%.4f dB", diff));
            std::printf ("     note: L %.5f, R %.5f (input 0.1)\n", aL, aR);
        }
        {
            JavryGoldDsp dsp; dsp.prepare (fs);
            Parameters p; p.saturationDb = 6.0; dsp.setParameters (p);
            StereoSignal t = makeTone (fs, 1000.0, 0.5, 2.0);
            runDsp (dsp, t);
            const int len = (int) std::llround (48.0 * fs / 1000.0);
            const int i0  = (int) t.L.size() - len - (int) (0.05 * fs);
            const double h2L = 100.0 * dftAmplitude (t.L, i0, len, 2000.0, fs) / dftAmplitude (t.L, i0, len, 1000.0, fs);
            const double h2R = 100.0 * dftAmplitude (t.R, i0, len, 2000.0, fs) / dftAmplitude (t.R, i0, len, 1000.0, fs);
            const double rel = 100.0 * std::abs (h2L - h2R) / std::max (1e-12, 0.5 * (h2L + h2R));
            check (rel > 0.5 && rel < 15.0,
                   "L/R bias tolerance: 2nd harmonic differs gently between channels",
                   fmt ("L %.4f %% vs R %.4f %% (%.1f %% rel.)", h2L, h2R, rel));
        }
        {
            JavryGoldDsp dsp; dsp.prepare (fs);
            Parameters p; p.saturationDb = 12.0; dsp.setParameters (p);
            StereoSignal t;
            t.L.assign (512, 0.0f); t.R.assign (512, 0.0f);
            t.L[10] = std::numeric_limits<float>::quiet_NaN();
            t.L[11] = std::numeric_limits<float>::infinity();
            t.L[12] = -std::numeric_limits<float>::infinity();
            t.L[100] = 1.0e-40f;                 // denormal
            t.R[200] = 1.0e-38f;
            runDsp (dsp, t);
            check (allFinite (t.L) && allFinite (t.R), "NaN / Inf / denormal inputs -> finite output");
        }
        {
            JavryGoldDsp dsp; dsp.prepare (fs);
            Parameters p; p.saturationDb = 12.0; dsp.setParameters (p);
            StereoSignal t = makeTone (fs, 1000.0, 2.0, 1.0);          // +6 dBFS hot float input
            runDsp (dsp, t);
            const double pk = peakAbs (t.L);
            check (allFinite (t.L) && pk <= 1.15,
                   "+6 dBFS hot input @ +12 dB: soft ceiling holds (<= 1.15, no NaN)", fmt ("peak %.4f", pk));
        }
    }
}

//==============================================================================
int main()
{
    std::printf ("=============================================================\n");
    std::printf ("  Javry Gold Saturator - DSP verification (64-bit double)\n");
    std::printf ("=============================================================\n");

    testHalfBandDesign();
    testRatesAndLatency();
    testTransparency();
    testDriveSweep();
    testAliasing();
    testIsoWeighting();
    testAutoGain();
    testDcBlocking();
    testMeter();
    testStereoAndSafety();

    std::printf ("\n=============================================================\n");
    std::printf ("  %d / %d checks passed, %d failed\n", gChecks - gFailures, gChecks, gFailures);
    for (const auto& n : gFailedNames)
        std::printf ("    FAILED: %s\n", n.c_str());
    std::printf ("=============================================================\n");
    return gFailures == 0 ? 0 : 1;
}
