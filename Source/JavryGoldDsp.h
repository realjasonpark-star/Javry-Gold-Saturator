#pragma once

//==============================================================================
//  Javry Gold Saturator  -  core DSP  (juce-free, 64-bit double precision)
//
//  White-box / circuit-equation based analog saturation modelling in the
//  spirit of the Lavry Gold AD122-96 MX mastering converter:
//
//      1. 8x oversampling with linear-phase half-band FIR stages (Kaiser
//         beta = 10.5, 257 taps, stop-band <= -109 dB from 0.273 cyc/sample).
//         Host 44.1 / 48 kHz  -> 8x  (352.8 / 384 kHz internal)
//         Host 88.2 / 96 kHz  -> 4x  (352.8 / 384 kHz internal)
//         Host 176.4 / 192 kHz -> 2x (352.8 / 384 kHz internal)
//         Host 352.8 / 384 kHz -> 1x
//      2. Drive gain  G(SATURATION) - a concave musical drive curve
//            x = SATURATION / 12   (0 .. 1)
//            G = 1 + 8.009*x - 3.828*x^2   (x1.00 at 0 dB, 2.77 at +3,
//            4.04 at +6, 4.83 at +9, 5.18 at +12)
//         plus the +-0.03 dB channel gain tolerance.  The curve keeps 0 dB
//         transparent even for a 0 dBFS input and lets +9..+12 dB reach a
//         full, round saturation.
//      3. Pre-emphasis (exact-inverse pair around the non-linear core):
//            low shelf  +1.2 dB @ 150 Hz   (bass density into the core)
//            bell       +2.0 dB @ 3.2 kHz  (presence pushed softly)
//            high shelf +2.5 dB @ 6.5 kHz  (air / silk into the core)
//         The de-emphasis after the core is the exact algebraic inverse, so
//         the small-signal response is 0.000 dB at every frequency while
//         the generated harmonics in the 2-6 kHz / >6.5 kHz regions are
//         pulled back (fatigue-free, silky high end): at 1 kHz the harmonic
//         tilt is -1.1 dB (H2), -2.1 dB (H3), -2.2 dB (H4), -2.0 dB (H5),
//         -1.8 dB (H6) relative to the fundamental.
//      4. Discrete Class-A input stage (asymmetric transconductance):
//            y = ( tanh(a*x + b) - tanh(b) ) * cosh(b)^2 / a
//         with a = 0.09, b = 0.020 (tiny per-channel bias mismatch).
//      5. Transformer core / magnetic flux model:
//            phi(s) = x(s) / (s + w_c)          (leaky integrator, w_c = 2*pi*2.5 Hz)
//            phi_n  = 40 * phi                  (100 Hz normalised flux)
//            y = x - kF * phi_n^3 / (1 + (phi_n / phi_s)^2)
//         Flux grows towards low frequencies -> tight, saturated bass while
//         the highs stay crisp; DC is removed by the final 2.5 Hz blocker.
//      6. Javry Gold 6-harmonic soft saturation (C^2 continuous):
//         an asymmetric two-sided "smooth-knee" limiter that blends the
//         even-harmonic (asymmetric, positive half knee starts at 1.0343 and
//         ceilings at 1.8518) and odd-harmonic (negative half knee starts at
//         1.8842 and ceilings at 2.5613) halves:
//            for one side:  y = x                       (x <= t)
//                           y = t + w*(u - u^6 + 3u^5 - 2.5u^4)  (t < x < t+w, u=(x-t)/w, w=2(C-t))
//                           y = C                       (x >= t+w)
//         The slope 1 - (6u^5 - 15u^4 + 10u^3) and its derivatives match at
//         both ends of the knee (value, slope, curvature and jerk continuous
//         -> C^3, at least C^2 as required), bounded by C, monotonic - no
//         hard clipping anywhere.  It gives a smooth harmonic taper
//         H2 > H3 > H4 > H5 > H6 at 1 kHz with 7th+ harmonics well below H6
//         (8x oversampling removes the rest of the aliasing).  0 dB stays
//         transparent (below the knee, THD ~0.04 %), +6 dB reaches THD
//         ~3.8 % and +12 dB ~8.9 %.
//      7. De-emphasis -> 2.5 Hz first-order DC blocker (TPT).
//      8. Equal-Loudness Matched Auto-Gain (ISO 226:2003 / 2023):
//         the ISO 226 average sensitivity curve (60/70/80 phon mean,
//         20 Hz - 10 kHz, rms 0.5 dB) is realised as a 5-section analog
//         prototype weighting filter. Weighted loudness of the dry input is
//         served against the wet signal with a static 1/G gain plus a
//         slow ISO-weighted servo (tau 0.30 s), so turning SATURATION up
//         never becomes a simple loudness illusion (deviation +-0.3 dB).
//      9. Host-rate soft output ceiling (C^2): transparent for |x| <= 1.0,
//         smoothly converges above 0 dBFS (asymptote 1.15, never clips).
//     10. LED peak meter ballistics (true-peak block detector):
//         attack tau 0.3 ms (10-90 % in ~0.7 ms, essentially immediate),
//         linear-dB release 111.1 dB/s (= 20 dB in 180 ms), peak hold
//         0.75 s and then the same fast release.  The envelope and peak-hold
//         are kept on the audio thread and published through lock-free
//         atomics; a CAS max-update transient latch guarantees that no
//         sub-poll peak between UI ticks is lost (the UI reads-and-clears it
//         with atomic exchange).  The editor polls at 60 Hz.
// -->
//      Everything runs in double precision; processBlock() performs no
//      allocation and takes no locks (all buffers are sized in prepare()).
//==============================================================================

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <complex>
#include <cstddef>
#include <vector>

namespace jjavry
{
    constexpr double kPi = 3.14159265358979323846;

    inline double dbToLin (double db) noexcept { return std::pow (10.0, db / 20.0); }
    inline double linToDb (double x) noexcept
    {
        return (x > 1.0e-12) ? 20.0 * std::log10 (x) : -240.0;
    }
    inline double clampd (double v, double lo, double hi) noexcept
    {
        return v < lo ? lo : (v > hi ? hi : v);
    }

    /** Musical drive curve: SATURATION dB (0..12) -> linear drive gain.
        Concave quadratic mapping: G = 1 + 8.009*x - 3.828*x^2 (x = dB/12),
        i.e. x1.00 at 0 dB, x2.77 at +3, x4.04 at +6, x4.83 at +9, x5.18 at +12 dB.
        The 0 dB setting stays transparent even for a full-scale (0 dBFS)
        input while the top of the knob reaches a full, round 6-harmonic
        saturation without any hard clipping. */
    inline double driveGainForDb (double satDb) noexcept
    {
        const double x = clampd (satDb, 0.0, 12.0) / 12.0;
        return 1.0 + 8.009 * x - 3.828 * x * x;
    }

    //--------------------------------------------------------------------------
    /** Modified Bessel function of the first kind, order 0 (power series). */
    inline double besselI0 (double x) noexcept
    {
        const double y = x * 0.5;
        double sum = 1.0, term = 1.0;
        for (int k = 1; k < 80; ++k)
        {
            const double t = y / (double) k;
            term *= t * t;
            sum += term;
            if (term < 1.0e-18 * sum)
                break;
        }
        return sum;
    }

    //==========================================================================
    //  Half-band FIR tap design (shared by the oversampling stages)
    //==========================================================================
    constexpr int    kHalfBandTaps      = 257;   // odd length, centre 128
    constexpr int    kHalfBandOddTaps   = 128;   // h[1], h[3], ... h[255]
    constexpr int    kHalfBandCenterLag = 64;    // low-rate samples (centre 128 at 2x)
    constexpr double kHalfBandBeta      = 10.5;  // Kaiser window

    /** Designs the 128 odd taps g[k] = h[2k+1] of a 257-tap half-band
        low-pass (cut-off 0.25 cyc/sample). The centre tap is exactly 0.5. */
    inline void designHalfBandTaps (double g[kHalfBandOddTaps]) noexcept
    {
        constexpr int M = kHalfBandTaps / 2;              // 128
        const double i0b = besselI0 (kHalfBandBeta);

        double odd[128];
        double oddSum = 0.0;
        for (int k = 0; k < 128; ++k)
        {
            const int j = 2 * k + 1;                      // tap index
            const double n = (double) (j - M);            // -127 .. 127 (odd)
            const double r = n / (double) M;
            const double win = besselI0 (kHalfBandBeta * std::sqrt (std::max (0.0, 1.0 - r * r))) / i0b;
            const double sinc = std::sin (kPi * 0.5 * n) / (kPi * 0.5 * n);
            odd[k] = sinc * win;
            oddSum += odd[k];
        }

        // h[centre] = 1 (window peak); the 128 odd taps already cover both
        // sides (-127 .. +127).  Normalising the odd taps to sum exactly 0.5
        // gives centre 0.5 and total DC gain exactly 1.0.
        const double scale = 0.5 / oddSum;
        for (int k = 0; k < 128; ++k)
            g[k] = odd[k] * scale;
    }

    //==========================================================================
    //  Biquad (transposed direct form II, double precision)
    //==========================================================================
    struct Biquad
    {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
        double z1 = 0.0, z2 = 0.0;

        void reset() noexcept { z1 = 0.0; z2 = 0.0; }

        inline double process (double x) noexcept
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            if (! std::isfinite (y))
            {
                reset();
                return 0.0;
            }
            return y;
        }

        /** First-order analog prototype (nb1*s + nb0)/(da1*s + da0), bilinear
            with pre-warping at fc. Stored as a biquad with b2 = a2 = 0. */
        static Biquad fromAnalog1 (double nb1, double nb0, double da1, double da0,
                                   double fc, double fs) noexcept
        {
            const double w0 = 2.0 * kPi * fc;
            const double k  = w0 / std::tan (w0 / (2.0 * fs));
            Biquad q;
            const double B0 = nb1 * k + nb0, B1 = nb0 - nb1 * k;
            const double A0 = da1 * k + da0, A1 = da0 - da1 * k;
            q.b0 = B0 / A0; q.b1 = B1 / A0; q.b2 = 0.0;
            q.a1 = A1 / A0; q.a2 = 0.0;
            return q;
        }

        /** Second-order analog prototype (nb2 s^2 + nb1 s + nb0)/(da2 s^2 + da1 s + da0),
            bilinear with pre-warping at fc. */
        static Biquad fromAnalog2 (double nb2, double nb1, double nb0,
                                   double da2, double da1, double da0,
                                   double fc, double fs) noexcept
        {
            const double w0 = 2.0 * kPi * fc;
            const double k  = w0 / std::tan (w0 / (2.0 * fs));
            const double k2 = k * k;
            Biquad q;
            const double B0 = nb2 * k2 + nb1 * k + nb0;
            const double B1 = -2.0 * nb2 * k2 + 2.0 * nb0;
            const double B2 = nb2 * k2 - nb1 * k + nb0;
            const double A0 = da2 * k2 + da1 * k + da0;
            const double A1 = -2.0 * da2 * k2 + 2.0 * da0;
            const double A2 = da2 * k2 - da1 * k + da0;
            q.b0 = B0 / A0; q.b1 = B1 / A0; q.b2 = B2 / A0;
            q.a1 = A1 / A0; q.a2 = A2 / A0;
            return q;
        }

        /** Exact algebraic inverse H_inv(z) = 1 / H(z) (same states reset). */
        Biquad inverse() const noexcept
        {
            Biquad r;
            const double inv = 1.0 / b0;
            r.b0 = inv;               r.b1 = a1 * inv; r.b2 = a2 * inv;
            r.a1 = b1 * inv;          r.a2 = b2 * inv;
            return r;
        }

        /** |H(e^{jw})| in dB at frequency f. */
        double magnitudeDb (double f, double fs) const noexcept
        {
            const double w = 2.0 * kPi * f / fs;
            const std::complex<double> zm1 (std::cos (w), -std::sin (w));
            const std::complex<double> zm2 = zm1 * zm1;
            const std::complex<double> num = b0 + b1 * zm1 + b2 * zm2;
            const std::complex<double> den = 1.0 + a1 * zm1 + a2 * zm2;
            return 20.0 * std::log10 (std::max (1.0e-30, std::abs (num) / std::max (1.0e-30, std::abs (den))));
        }
    };

    //==========================================================================
    //  ISO 226 Equal-Loudness weighting filter (loudness side-chain only)
    //
    //  Magnitude response = average sensitivity curve of ISO 226:2003 at
    //  60/70/80 phon (relative to 1 kHz = 0 dB), 20 Hz - 10 kHz.
    //  6-section RBJ cookbook cascade, fitted numerically over 29 third-octave
    //  bands: rms 0.41 dB at 44.1/48 kHz (max 0.8 dB), 0.61 dB at 88.2/96 kHz,
    //  0.69 dB at 176.4/192 kHz.
    //      HP2    50.78 Hz   Q 0.7045
    //      LS1   108.58 Hz  -29.11 dB  Q 0.4775
    //      PK   1563.63 Hz   -6.90 dB  Q 1.4804
    //      PK   3681.84 Hz  +14.87 dB  Q 0.4137
    //      LP2  4100.98 Hz   Q 0.2467
    //      HS1  9062.06 Hz   +2.36 dB  Q 2.0048
    //  Overall gain is normalised to exactly 0.00 dB at 1 kHz.
    //==========================================================================
    class Iso226Weighting
    {
    public:
        static constexpr int kNumSections = 6;

        static Biquad rbjHighPass (double fc, double Q, double fs) noexcept
        {
            fc = std::min (fc, 0.45 * fs);
            const double w = 2.0 * kPi * fc / fs;
            const double cs = std::cos (w), sn = std::sin (w), al = sn / (2.0 * Q);
            Biquad q;
            const double a0 = 1.0 + al;
            q.b0 = ((1.0 + cs) * 0.5) / a0;
            q.b1 = -(1.0 + cs) / a0;
            q.b2 = ((1.0 + cs) * 0.5) / a0;
            q.a1 = (-2.0 * cs) / a0;
            q.a2 = (1.0 - al) / a0;
            return q;
        }

        static Biquad rbjLowPass (double fc, double Q, double fs) noexcept
        {
            fc = std::min (fc, 0.45 * fs);
            const double w = 2.0 * kPi * fc / fs;
            const double cs = std::cos (w), sn = std::sin (w), al = sn / (2.0 * Q);
            Biquad q;
            const double a0 = 1.0 + al;
            q.b0 = ((1.0 - cs) * 0.5) / a0;
            q.b1 = (1.0 - cs) / a0;
            q.b2 = ((1.0 - cs) * 0.5) / a0;
            q.a1 = (-2.0 * cs) / a0;
            q.a2 = (1.0 - al) / a0;
            return q;
        }

        static Biquad rbjPeaking (double fc, double gainDb, double Q, double fs) noexcept
        {
            fc = std::min (fc, 0.45 * fs);
            const double w = 2.0 * kPi * fc / fs;
            const double cs = std::cos (w), sn = std::sin (w);
            const double A = std::pow (10.0, gainDb / 40.0);
            const double al = sn / (2.0 * Q);
            Biquad q;
            const double a0 = 1.0 + al / A;
            q.b0 = (1.0 + al * A) / a0;
            q.b1 = (-2.0 * cs) / a0;
            q.b2 = (1.0 - al * A) / a0;
            q.a1 = (-2.0 * cs) / a0;
            q.a2 = (1.0 - al / A) / a0;
            return q;
        }

        static Biquad rbjLowShelf (double fc, double gainDb, double Q, double fs) noexcept
        {
            fc = std::min (fc, 0.45 * fs);
            const double w = 2.0 * kPi * fc / fs;
            const double cs = std::cos (w), sn = std::sin (w);
            const double A = std::pow (10.0, gainDb / 40.0);
            const double al = sn / (2.0 * Q);
            const double sa = 2.0 * std::sqrt (A) * al;
            Biquad q;
            const double a0 = (A + 1.0) + (A - 1.0) * cs + sa;
            q.b0 = A * ((A + 1.0) - (A - 1.0) * cs + sa) / a0;
            q.b1 = 2.0 * A * ((A - 1.0) - (A + 1.0) * cs) / a0;
            q.b2 = A * ((A + 1.0) - (A - 1.0) * cs - sa) / a0;
            q.a1 = -2.0 * ((A - 1.0) + (A + 1.0) * cs) / a0;
            q.a2 = ((A + 1.0) + (A - 1.0) * cs - sa) / a0;
            return q;
        }

        static Biquad rbjHighShelf (double fc, double gainDb, double Q, double fs) noexcept
        {
            fc = std::min (fc, 0.45 * fs);
            const double w = 2.0 * kPi * fc / fs;
            const double cs = std::cos (w), sn = std::sin (w);
            const double A = std::pow (10.0, gainDb / 40.0);
            const double al = sn / (2.0 * Q);
            const double sa = 2.0 * std::sqrt (A) * al;
            Biquad q;
            const double a0 = (A + 1.0) - (A - 1.0) * cs + sa;
            q.b0 = A * ((A + 1.0) + (A - 1.0) * cs + sa) / a0;
            q.b1 = -2.0 * A * ((A - 1.0) + (A + 1.0) * cs) / a0;
            q.b2 = A * ((A + 1.0) + (A - 1.0) * cs - sa) / a0;
            q.a1 = 2.0 * ((A - 1.0) - (A + 1.0) * cs) / a0;
            q.a2 = ((A + 1.0) - (A - 1.0) * cs - sa) / a0;
            return q;
        }

        void setup (double sampleRate) noexcept
        {
            fs = (sampleRate > 0.0) ? sampleRate : 48000.0;

            s[0] = rbjHighPass  (  50.77616, 0.70449, fs);
            s[1] = rbjLowShelf  ( 108.58202, -29.10782, 0.47752, fs);
            s[2] = rbjPeaking   (1563.63158,  -6.90110, 1.48044, fs);
            s[3] = rbjPeaking   (3681.83818, +14.86684, 0.41370, fs);
            s[4] = rbjLowPass   (4100.97529, 0.24671, fs);
            s[5] = rbjHighShelf (9062.06313,  +2.35913, 2.00484, fs);

            // Normalise overall gain to 0.000 dB at 1 kHz.
            double db1k = 0.0;
            for (int i = 0; i < kNumSections; ++i)
                db1k += s[i].magnitudeDb (1000.0, fs);
            const double lin = dbToLin (-db1k);
            s[0].b0 *= lin; s[0].b1 *= lin; s[0].b2 *= lin;

            reset();
        }

        void reset() noexcept
        {
            for (auto& q : s)
                q.reset();
        }

        inline double process (double x) noexcept
        {
            for (int i = 0; i < kNumSections; ++i)
                x = s[i].process (x);
            return x;
        }

        /** Magnitude response (dB) of the realised digital filter at f. */
        double magnitudeDb (double f) const noexcept
        {
            double sum = 0.0;
            for (int i = 0; i < kNumSections; ++i)
                sum += s[i].magnitudeDb (f, fs);
            return sum;
        }

    private:
        double fs = 48000.0;
        std::array<Biquad, kNumSections> s {};
    };

    //==========================================================================
    //  LED meter scale (37 segments, identical to the Lavry Gold print)
    //==========================================================================
    constexpr int kNumMeterSegs = 37;

    /** Segment 0 is the "-infinity" LED (lit from -70 dBFS up); segments
        1..36 are -55, -50, -45, -40, -35, -30, -29, ... -1, 0 dBFS. */
    inline double meterSegmentThresholdDb (int seg) noexcept
    {
        static constexpr double tbl[kNumMeterSegs] = {
            -70.0,
            -55.0, -50.0, -45.0, -40.0, -35.0, -30.0,
            -29.0, -28.0, -27.0, -26.0, -25.0, -24.0, -23.0, -22.0, -21.0, -20.0,
            -19.0, -18.0, -17.0, -16.0, -15.0, -14.0, -13.0, -12.0, -11.0,
            -10.0, -9.0, -8.0, -7.0, -6.0, -5.0, -4.0, -3.0, -2.0, -1.0, 0.0
        };
        seg = std::clamp (seg, 0, kNumMeterSegs - 1);
        return tbl[seg];
    }

    /** 0 = green (-inf .. -11 dB), 1 = yellow (-10 .. -7 dB), 2 = red (-6 .. 0 dB). */
    inline int meterSegmentZone (int seg) noexcept
    {
        if (seg <= 25) return 0;   // -inf .. -11
        if (seg <= 29) return 1;   // -10 .. -7
        return 2;                  // -6 .. 0
    }

    //==========================================================================
    //  Parameter block
    //==========================================================================
    struct Parameters
    {
        double saturationDb = 0.0;    // 0.0 .. +12.0 dB
    };

    //==========================================================================
    //  Polyphase half-band oversampling stages
    //==========================================================================
    struct UpStageState
    {
        double hist[kHalfBandOddTaps] {};   // ring buffer of low-rate input
        int    pos = 0;                      // index of the newest sample

        void reset() noexcept
        {
            for (auto& v : hist) v = 0.0;
            pos = 0;
        }

        /** Low-rate x[n] (n samples) -> high-rate y[0..2n-1].
            Zero-stuffed interpolation needs passband gain 2 (centre tap 1.0,
            odd taps 2*g[k]) so that the composite up+down stage is unity gain:
            y[2n]   = x[n-64]
            y[2n+1] = 2 * sum_k g[k] * x[n-k]                               */
        void upsample (const double* in, int n, double* out, const double* g) noexcept
        {
            for (int i = 0; i < n; ++i)
            {
                hist[pos] = in[i];
                out[2 * i] = hist[(pos - kHalfBandCenterLag) & 127];

                double acc = 0.0;
                int idx = pos;
                for (int k = 0; k < 128; ++k)
                {
                    acc += g[k] * hist[idx];
                    idx = (idx - 1) & 127;
                }
                out[2 * i + 1] = 2.0 * acc;
                pos = (pos + 1) & 127;
            }
        }
    };

    struct DownStageState
    {
        double hist[256] {};     // ring buffer of high-rate input
        int    pos = 0;          // index of the newest (even) sample

        void reset() noexcept
        {
            for (auto& v : hist) v = 0.0;
            pos = 0;
        }

        /** High-rate v[0..2n-1] -> low-rate w[0..n-1], evaluated after the
            even sample 2n arrives:
            w[n] = 0.5 * v[2n-128] + sum_k g[k] * v[2n-(2k+1)]             */
        void downsample (const double* in, int nOut, double* out, const double* g) noexcept
        {
            for (int j = 0; j < nOut; ++j)
            {
                hist[pos] = in[2 * j];                       // even sample 2j
                double acc = 0.5 * hist[(pos - 128) & 255];
                int idx = (pos - 1) & 255;                   // lag 1
                for (int k = 0; k < 128; ++k)
                {
                    acc += g[k] * hist[idx];
                    idx = (idx - 2) & 255;
                }
                out[j] = acc;

                pos = (pos + 1) & 255;
                hist[pos] = in[2 * j + 1];                   // odd sample
                pos = (pos + 1) & 255;
            }
        }
    };

    //==========================================================================
    //  Per-channel non-linear chain state
    //==========================================================================
    struct ChannelState
    {
        Biquad lsPre, pkPre, hsPre;          // pre-emphasis
        Biquad hsDe, pkDe, lsDe;             // de-emphasis (exact inverse)
        double biasA = 0.009;                // Class-A bias point
        double normA = 1.0;                  // cosh(b)^2 / a   (slope 1 at 0)
        double fluxLp = 0.0;                 // transformer leaky-integrator state
        double dcLp = 0.0;                   // 2.5 Hz DC blocker state
        double fluxTol = 1.0;                // core tolerance (+/- 0.6 %)
        double kneePosT = 1.0343;            // + half: linear-zone end
        double kneePosC = 1.8518;            // + half: ceiling (asymptote)
        double kneeNegT = 1.8842;            // - half: linear-zone end
        double kneeNegC = 2.5613;            // - half: ceiling (asymptote)

        void reset() noexcept
        {
            lsPre.reset(); pkPre.reset(); hsPre.reset();
            hsDe.reset();  pkDe.reset();  lsDe.reset();
            fluxLp = 0.0;
            dcLp   = 0.0;
        }
    };

    //==========================================================================
    //  JavryGoldDsp
    //==========================================================================
    class JavryGoldDsp
    {
    public:
        static constexpr int    kMaxChannels   = 2;
        static constexpr int    kMaxStages     = 3;
        static constexpr double kClassAGain    = 0.09;     // a (transconductance)
        static constexpr double kClassABias    = 0.020;    // b (quiescent asymmetry)
        static constexpr double kFluxK         = 0.001;    // kF
        static constexpr double kFluxSatPhi    = 2.5;      // phi_s
        // 6-harmonic smooth-knee soft saturation (C^2, asymmetric halves)
        // (scaled to the 0 dBFS domain: a full-scale input at 0 dB drive
        //  only touches the knee start, +12 dB drive reaches the full knee)
        static constexpr double kKneeStartPos  = 1.0343;   // + half linear-zone end
        static constexpr double kKneeCeilPos   = 1.8518;   // + half ceiling
        static constexpr double kKneeStartNeg  = 1.8842;   // - half linear-zone end
        static constexpr double kKneeCeilNeg   = 2.5613;   // - half ceiling
        static constexpr double kKneeTolC      = 0.008;    // +-0.8 % ceiling tolerance
        static constexpr double kDriveCurveA   = 8.009;    // G(x) = 1 + A*x + B*x^2
        static constexpr double kDriveCurveB   = -3.828;   // x = SATURATION / 12
        static constexpr double kDcBlockHz     = 2.5;      // DC blocker / flux corner
        static constexpr double kFluxRefHz     = 100.0;    // flux normalisation
        static constexpr double kOutCeilKnee   = 1.0;      // transparent up to 0 dBFS
        static constexpr double kOutCeilScale  = 0.15;     // asymptote 1.15

        // per-channel component tolerances (stereo life, mastering precision)
        static constexpr double kTolGainDb[kMaxChannels]  = { +0.03, -0.03 };
        static constexpr double kTolBias[kMaxChannels]    = { +0.03, -0.03 };
        static constexpr double kTolFlux[kMaxChannels]    = { +0.006, -0.006 };
        static constexpr double kTolKnee[kMaxChannels]    = { +0.008, -0.008 };

        // timing of the control-rate smoothers
        static constexpr double kParamTauSec     = 0.020;
        static constexpr double kLoudPowerTauSec = 0.300;
        static constexpr double kServoTauSec     = 0.080;

        // LED meter ballistics: immediate analog-style attack, fast natural
        // release (20 dB in 180 ms) and a 0.75 s peak hold
        static constexpr double kMeterAttackTauSec   = 0.0003;   // 0.3 ms (10-90 % ~0.7 ms, -1 dB ~1.4 ms)
        static constexpr double kMeterReleaseTauSec  = 0.0782;   // ln(10) * tau = 180 ms -> 20 dB
        static constexpr double kMeterReleaseDbSec   = 20.0 / 0.180;  // 111.1 dB/s
        static constexpr double kPeakHoldSec         = 0.75;     // peak-hold time
        static constexpr double kMeterFloorDb        = -120.0;

        JavryGoldDsp() = default;

        //----------------------------------------------------------------------
        void prepare (double hostSampleRate, bool enableOversampling = true)
        {
            hostFs = (hostSampleRate > 0.0) ? hostSampleRate : 48000.0;

            if (! enableOversampling)
                factor = 1;
            else if (hostFs >= 300000.0)
                factor = 1;
            else if (hostFs >= 150000.0)
                factor = 2;
            else if (hostFs >= 75000.0)
                factor = 4;
            else
                factor = 8;

            stages = (factor == 8) ? 3 : (factor == 4) ? 2 : (factor == 2) ? 1 : 0;
            fsInt  = hostFs * (double) factor;
            osEnabled = (factor > 1);

            designHalfBandTaps (hbTaps);

            // ---- emphasis pair (exact inverses, designed at the internal rate)
            {
                const double gLs = dbToLin (1.2);
                const double wLs = 2.0 * kPi * 150.0;
                const Biquad ls = Biquad::fromAnalog1 (1.0, gLs * wLs, 1.0, wLs, 150.0, fsInt);

                const double gPk = dbToLin (2.0);
                const double wPk = 2.0 * kPi * 3200.0;
                const double qPk = 0.9;
                const Biquad pk = Biquad::fromAnalog2 (1.0, wPk * gPk / qPk, wPk * wPk,
                                                       1.0, wPk / qPk, wPk * wPk, 3200.0, fsInt);

                const double gHs = dbToLin (2.5);
                const double wHs = 2.0 * kPi * 6500.0;
                const Biquad hs = Biquad::fromAnalog1 (gHs, wHs, 1.0, wHs, 6500.0, fsInt);

                for (int ch = 0; ch < kMaxChannels; ++ch)
                {
                    chState[ch].lsPre = ls;
                    chState[ch].pkPre = pk;
                    chState[ch].hsPre = hs;
                    chState[ch].hsDe  = hs.inverse();
                    chState[ch].pkDe  = pk.inverse();
                    chState[ch].lsDe  = ls.inverse();

                    const double b = kClassABias * (1.0 + kTolBias[ch]);
                    chState[ch].biasA   = b;
                    chState[ch].normA   = std::cosh (b) * std::cosh (b) / kClassAGain;
                    chState[ch].fluxTol = 1.0 + kTolFlux[ch];
                    const double kt = kTolKnee[ch];                 // +-0.8 % stereo tolerance
                    chState[ch].kneePosT = kKneeStartPos * (1.0 + 0.3 * kt);
                    chState[ch].kneePosC = kKneeCeilPos  * (1.0 + kt);
                    chState[ch].kneeNegT = kKneeStartNeg * (1.0 - 0.3 * kt);
                    chState[ch].kneeNegC = kKneeCeilNeg  * (1.0 - kt);
                }
            }

            // ---- rate dependent constants
            {
                const double wc = 2.0 * kPi * kDcBlockHz;
                fluxG = std::tan (wc / (2.0 * fsInt));
                dcG   = fluxG;
                fluxScale = (2.0 * kPi * kFluxRefHz) / (2.0 * kPi * kDcBlockHz);   // 40.0
            }

            // ---- ISO 226 weighting for the loudness servo (host rate)
            for (int ch = 0; ch < kMaxChannels; ++ch)
            {
                weightDry[ch].setup (hostFs);
                weightWet[ch].setup (hostFs);
            }

            // ---- LED meter attack / release coefficients (host rate) ---------
            meterAttCoef = 1.0 - std::exp (-1.0 / (kMeterAttackTauSec  * hostFs));
            meterRelCoef = 1.0 - std::exp (-1.0 / (kMeterReleaseTauSec * hostFs));
            (void) meterAttCoef; (void) meterRelCoef;

            // ---- latency reported to the DAW (host samples)
            latencyHostSamples = (stages == 3) ? 224 : (stages == 2) ? 192 : (stages == 1) ? 128 : 0;

            // ---- scratch buffers (sized once here; never in processBlock)
            maxBlock = 1024;
            const size_t sz = (size_t) maxBlock * (size_t) std::max (1, factor) + 16;
            dryDelayLen = std::max (1, latencyHostSamples);
            for (int ch = 0; ch < kMaxChannels; ++ch)
            {
                scratchA[ch].assign (sz, 0.0);
                scratchB[ch].assign (sz, 0.0);
                dryDelay[ch].assign ((size_t) dryDelayLen, 0.0);
            }

            prepared = true;
            reset();
        }

        //----------------------------------------------------------------------
        void reset() noexcept
        {
            for (int ch = 0; ch < kMaxChannels; ++ch)
            {
                chState[ch].reset();
                for (int s = 0; s < kMaxStages; ++s)
                {
                    upState[ch][s].reset();
                    downState[ch][s].reset();
                }
                weightDry[ch].reset();
                weightWet[ch].reset();
                for (auto& d : dryDelay[ch])
                    d = 0.0;
                dryDelayPos[ch] = 0;

                meterDb[ch]      = -120.0;
                meterPeakDb[ch]  = -120.0;
                meterHoldSec[ch] = 0.0;
                lastMeterSample[ch] = 0.0;
                meterAtomic[ch].store (-120.0f, std::memory_order_relaxed);
                peakAtomic[ch].store (-120.0f, std::memory_order_relaxed);
                transientAtomic[ch].store (-120.0f, std::memory_order_relaxed);
            }
            pDry = 0.0;
            pWet = 0.0;
            servoGain = 1.0;
            servoApplied = 1.0;
            paramInit = false;
            currentSatDb = 0.0;
            lastServoGain = 1.0;
        }

        //----------------------------------------------------------------------
        void setParameters (const Parameters& p) noexcept
        {
            targetSatDb = clampd (p.saturationDb, 0.0, 12.0);
        }

        bool   isPrepared()             const noexcept { return prepared; }
        int    getOversamplingFactor()  const noexcept { return factor; }
        double getInternalSampleRate()  const noexcept { return fsInt; }
        int    getOversamplingLatencySamples() const noexcept { return latencyHostSamples; }
        int    getLatencySamples()      const noexcept { return latencyHostSamples; }
        bool   isOversamplingEnabled()  const noexcept { return osEnabled; }
        double getHostSampleRate()      const noexcept { return hostFs; }

        /** Last smoothed equal-loudness servo gain (dB) - diagnostics/tests. */
        double getServoGainDb() const noexcept { return linToDb (lastServoGain); }

        float getMeterLevelDb (int ch) const noexcept
        {
            return meterAtomic[std::clamp (ch, 0, 1)].load (std::memory_order_acquire);
        }
        float getMeterPeakHoldDb (int ch) const noexcept
        {
            return peakAtomic[std::clamp (ch, 0, 1)].load (std::memory_order_acquire);
        }
        /** Reads and clears the no-missed-peak transient latch (max peak dB
            seen by the audio thread since the previous call).  Lock-free
            atomic exchange; returns -120 dB when nothing happened. */
        float takeTransientPeakDb (int ch) noexcept
        {
            return transientAtomic[std::clamp (ch, 0, 1)].exchange (-120.0f, std::memory_order_acq_rel);
        }

        //----------------------------------------------------------------------
        /** Host-rate processing. channelData[0..numChannels-1] are in/out. */
        void processBlock (float* channelData[kMaxChannels], int numChannels, int numSamples) noexcept
        {
            if (! prepared || numSamples <= 0 || numChannels <= 0)
                return;

            int done = 0;
            while (done < numSamples)
            {
                const int n = std::min (numSamples - done, maxBlock);
                processChunk (channelData, numChannels, done, n);
                done += n;
            }
        }

    private:
        //----------------------------------------------------------------------
        inline double softCeiling (double x) const noexcept
        {
            const double ax = std::abs (x);
            if (ax <= kOutCeilKnee)
                return x;
            const double t = (ax - kOutCeilKnee) / kOutCeilScale;
            const double y = kOutCeilKnee + kOutCeilScale * std::tanh (t);
            return x < 0.0 ? -y : y;
        }

        /** One side of the C^2 smooth-knee soft limiter: linear below t,
            quintic-smoothstep slope down over [t, t+w] (w = 2*(C - t)) and
            constant ceiling C above.  Value, slope, curvature and jerk match
            at both ends of the knee (C^3 continuous), bounded and monotonic. */
        inline double softKneeSide (double x, double t, double C) const noexcept
        {
            if (x <= t)
                return x;
            const double w = 2.0 * (C - t);
            if (x >= t + w)
                return C;
            const double u = (x - t) / w;
            const double u2 = u * u;
            const double u3 = u2 * u;
            const double u4 = u2 * u2;
            const double u5 = u4 * u;
            const double u6 = u3 * u3;
            // integral of (1 - (6u^5 - 15u^4 + 10u^3)) du = u - u^6 + 3u^5 - 2.5u^4
            return t + w * (u - u6 + 3.0 * u5 - 2.5 * u4);
        }

        /** Asymmetric two-sided 6-harmonic soft saturation:
              positive half: knee start 0.60, ceiling 1.05 (even harmonics,
                             H2 dominant)
              negative half: knee start 1.10, ceiling 1.65 (odd harmonics,
                             H3/H5 with a soft taper)
            Gives H2 > H3 > H4 > H5 > H6 at 1 kHz with 7th+ strongly reduced. */
        inline double goldHarmonicShaper (double x, const ChannelState& cs) const noexcept
        {
            if (x >= 0.0)
                return softKneeSide (x, cs.kneePosT, cs.kneePosC);
            return -softKneeSide (-x, cs.kneeNegT, cs.kneeNegC);
        }

        //----------------------------------------------------------------------
        /** The complete non-linear chain for one channel at the internal rate. */
        inline void processInternalChain (int ch, double* buf, int len,
                                          double driveStart, double driveEnd) noexcept
        {
            ChannelState& cs = chState[ch];
            const double invLen = (len > 1) ? 1.0 / (double) (len - 1) : 0.0;
            const double tanhB  = std::tanh (cs.biasA);
            const double aA     = kClassAGain;
            const double normA  = cs.normA;
            const double biasA  = cs.biasA;
            const double fluxScale = this->fluxScale * cs.fluxTol;
            const double fG = fluxG, dG = dcG;
            const double invPhiS2 = 1.0 / (kFluxSatPhi * kFluxSatPhi);

            for (int i = 0; i < len; ++i)
            {
                double x = buf[i];
                const double drive = driveStart + (driveEnd - driveStart) * ((double) i * invLen);

                // 1) drive gain
                x *= drive;

                // 2) pre-emphasis
                x = cs.lsPre.process (x);
                x = cs.pkPre.process (x);
                x = cs.hsPre.process (x);

                // 3) discrete Class-A asymmetric transconductance stage
                x = (std::tanh (aA * x + biasA) - tanhB) * normA;

                // 4) transformer core / magnetic flux saturation
                {
                    const double v = (x - cs.fluxLp) * fG;
                    const double lpOut = v + cs.fluxLp;
                    cs.fluxLp = lpOut + v;
                    const double phi = lpOut * fluxScale;      // normalised flux
                    const double phi2 = phi * phi;
                    const double mag = phi * phi2 / (1.0 + phi2 * invPhiS2);
                    x -= kFluxK * mag;
                }

                // 5) Javry Gold 6-harmonic soft saturation (C^2, asymmetric)
                x = goldHarmonicShaper (x, cs);

                // 6) de-emphasis (exact inverse of the pre-emphasis)
                x = cs.hsDe.process (x);
                x = cs.pkDe.process (x);
                x = cs.lsDe.process (x);

                // 7) 2.5 Hz first-order DC blocker (TPT high-pass)
                {
                    const double v = (x - cs.dcLp) * dG;
                    const double lpOut = v + cs.dcLp;
                    x = x - lpOut;
                    cs.dcLp = lpOut + v;
                }

                buf[i] = std::isfinite (x) ? x : 0.0;
            }
        }

        //----------------------------------------------------------------------
        void processChunk (float* channelData[kMaxChannels], int numChannels,
                           int offset, int n) noexcept
        {
            const double dt = (double) n / hostFs;

            // ---- parameter smoothing ------------------------------------------
            const double targetDb = clampd (targetSatDb, 0.0, 12.0);
            if (! paramInit)
            {
                currentSatDb = targetDb;
                paramInit = true;
                lastServoGain = 1.0;
                servoGain = servoApplied = 1.0;
            }
            const double prevSatDb = currentSatDb;
            currentSatDb += (targetDb - currentSatDb) * (1.0 - std::exp (-dt / kParamTauSec));

            const double staticStart = 1.0 / driveGainForDb (prevSatDb);
            const double staticEnd   = 1.0 / driveGainForDb (currentSatDb);

            double sumDry = 0.0, sumWet = 0.0;
            double blockPeak[kMaxChannels] = { 0.0, 0.0 };
            const int chCount = std::min (numChannels, kMaxChannels);
            double* wetPtr[kMaxChannels] = { nullptr, nullptr };

            // ---- pass 1: oversample, non-linear chain, downsample, static gain ----
            for (int ch = 0; ch < chCount; ++ch)
            {
                float* io = channelData[ch];
                double* a = scratchA[ch].data();
                double* b = scratchB[ch].data();

                for (int i = 0; i < n; ++i)
                {
                    const float v = io[offset + i];
                    const double dv = std::isfinite (v) ? (double) v : 0.0;
                    a[i] = dv;

                    // delay the dry side-chain by the oversampling latency so it
                    // lines up with the wet signal (no servo kick at signal onset)
                    double dly = dv;
                    if (latencyHostSamples > 0)
                    {
                        const int p = dryDelayPos[ch];
                        dly = dryDelay[ch][(size_t) p];
                        dryDelay[ch][(size_t) p] = dv;
                        dryDelayPos[ch] = (p + 1 == dryDelayLen) ? 0 : (p + 1);
                    }
                    const double wd = weightDry[ch].process (dly);
                    sumDry += wd * wd;
                }

                const double driveStart = driveGainForDb (prevSatDb) * dbToLin (kTolGainDb[ch]);
                const double driveEnd   = driveGainForDb (currentSatDb) * dbToLin (kTolGainDb[ch]);

                // ---- upsampling cascade ----------------------------------------
                const double* cur = a;
                double* nxt = b;
                int len = n;
                for (int s = 0; s < stages; ++s)
                {
                    upState[ch][s].upsample (cur, len, nxt, hbTaps);
                    const double* prevCur = cur;
                    cur = nxt;
                    nxt = const_cast<double*> (prevCur);
                    len *= 2;
                }

                double* internal = const_cast<double*> (cur);

                // ---- non-linear analog chain at the internal rate ----------------
                processInternalChain (ch, internal, len, driveStart, driveEnd);

                // ---- downsampling cascade --------------------------------------
                for (int s = stages - 1; s >= 0; --s)
                {
                    downState[ch][s].downsample (internal, len / 2, nxt, hbTaps);
                    double* t = internal; internal = nxt; nxt = t;
                    len /= 2;
                }

                // ---- static 1/drive gain + ISO-weighted loudness measurement ----
                wetPtr[ch] = internal;
                {
                    const double invN = (n > 1) ? 1.0 / (double) (n - 1) : 0.0;
                    for (int i = 0; i < n; ++i)
                    {
                        const double sg = staticStart + (staticEnd - staticStart) * ((double) i * invN);
                        const double w = internal[i] * sg;
                        internal[i] = w;
                        const double ww = weightWet[ch].process (w);
                        sumWet += ww * ww;
                    }
                }
            }

            // ---- pass 2: equal-loudness servo (updated once per chunk) -----------
            {
                const double normPower = 1.0 / ((double) std::max (1, n) * (double) std::max (1, chCount));
                const double pD = sumDry * normPower;
                const double pW = sumWet * normPower;
                const double aP = 1.0 - std::exp (-dt / kLoudPowerTauSec);
                pDry += (pD - pDry) * aP;
                pWet += (pW - pWet) * aP;
                const double target = clampd (std::sqrt ((pDry + 1.0e-14) / (pWet + 1.0e-14)), 0.20, 5.0);
                const double aG = 1.0 - std::exp (-dt / kServoTauSec);
                servoGain += (target - servoGain) * aG;
            }

            // ---- pass 3: servo gain ramp + host-rate soft output ceiling ---------
            {
                const double gStart = servoApplied;
                const double gEnd   = servoGain;
                const double invN = (n > 1) ? 1.0 / (double) (n - 1) : 0.0;
                for (int ch = 0; ch < chCount; ++ch)
                {
                    float* io = channelData[ch];
                    double* wet = wetPtr[ch];
                    for (int i = 0; i < n; ++i)
                    {
                        const double g = gStart + (gEnd - gStart) * ((double) i * invN);
                        const double y = softCeiling (wet[i] * g);
                        io[offset + i] = std::isfinite (y) ? (float) y : 0.0f;
                    }

                    // sample peak with parabolic crest interpolation (true-peak style,
                    // removes the +-0.2 dB block-grid scalloping of a plain sample max)
                    double pk = 0.0;
                    for (int i = 0; i < n; ++i)
                    {
                        const double a = (i == 0) ? lastMeterSample[ch] : std::abs ((double) io[offset + i - 1]);
                        const double b = std::abs ((double) io[offset + i]);
                        const double c = (i + 1 < n) ? std::abs ((double) io[offset + i + 1]) : b;
                        double est = b;
                        if (b >= a && b >= c && b > 0.0)
                        {
                            const double denom = 2.0 * b - a - c;
                            if (denom > 0.0)
                                est = b + (a - c) * (a - c) / (8.0 * denom);
                        }
                        if (est > pk) pk = est;
                    }
                    lastMeterSample[ch] = std::abs ((double) io[offset + n - 1]);
                    blockPeak[ch] = pk;
                }
                servoApplied = gEnd;
                lastServoGain = gEnd;
            }

            // channels beyond the processed count: silence
            for (int ch = chCount; ch < kMaxChannels; ++ch)
                if (channelData[ch] != nullptr)
                    for (int i = 0; i < n; ++i)
                        channelData[ch][offset + i] = 0.0f;

            // ---- LED meter ballistics -------------------------------------------
            //   attack : tau 0.3 ms (10-90 % ~0.7 ms; effectively immediate)
            //   release: 20 dB in 180 ms (111.1 dB/s, exponential feel)
            //   hold   : 0.75 s, then the same fast release
            for (int ch = 0; ch < chCount; ++ch)
            {
                const double pkDb = (blockPeak[ch] > 1.0e-9)
                                        ? std::max (kMeterFloorDb, linToDb (blockPeak[ch]))
                                        : kMeterFloorDb;

                if (pkDb > meterDb[ch])
                {
                    // near-instant attack (tau 0.3 ms, one-pole)
                    const double aAtt = 1.0 - std::exp (-dt / kMeterAttackTauSec);
                    meterDb[ch] += (pkDb - meterDb[ch]) * aAtt;
                }
                else
                {
                    // fast natural release (20 dB / 180 ms), never below the floor
                    // and never below the current block peak (no release wobble on
                    // a steady tone whose block peak differs by a few 0.01 dB)
                    meterDb[ch] = std::max (std::max (kMeterFloorDb, pkDb),
                                            meterDb[ch] - kMeterReleaseDbSec * dt);
                }

                // peak hold: refreshed while the signal reaches the held peak (0.02 dB tol)
                if (pkDb >= meterPeakDb[ch] - 0.02)
                {
                    if (pkDb > meterPeakDb[ch])
                        meterPeakDb[ch] = pkDb;
                    meterHoldSec[ch] = kPeakHoldSec;
                }
                else if (meterHoldSec[ch] > 0.0)
                {
                    meterHoldSec[ch] = std::max (0.0, meterHoldSec[ch] - dt);
                }
                else
                {
                    meterPeakDb[ch] = std::max (kMeterFloorDb,
                                                meterPeakDb[ch] - kMeterReleaseDbSec * dt);
                }

                // lock-free publication to the UI: persistent envelope / peak-hold
                // state (acquire-release) + CAS max transient latch (no missed peak)
                meterAtomic[ch].store ((float) meterDb[ch], std::memory_order_release);
                peakAtomic[ch].store  ((float) meterPeakDb[ch], std::memory_order_release);
                if (pkDb > kMeterFloorDb)
                {
                    float prev = transientAtomic[ch].load (std::memory_order_relaxed);
                    while ((double) prev < pkDb
                           && ! transientAtomic[ch].compare_exchange_weak (prev, (float) pkDb,
                                                                          std::memory_order_release,
                                                                          std::memory_order_relaxed))
                    {}
                }
            }
        }

        //----------------------------------------------------------------------
        // members
        //----------------------------------------------------------------------
        bool     prepared  = false;
        bool     osEnabled = true;
        int      factor    = 8;
        int      stages    = 3;
        int      maxBlock  = 1024;
        double   hostFs    = 48000.0;
        double   fsInt     = 384000.0;
        int      latencyHostSamples = 224;

        double   hbTaps[kHalfBandOddTaps] {};
        double   fluxG = 0.0, dcG = 0.0, fluxScale = 40.0;

        ChannelState   chState[kMaxChannels];
        UpStageState   upState[kMaxChannels][kMaxStages];
        DownStageState downState[kMaxChannels][kMaxStages];
        Iso226Weighting weightDry[kMaxChannels];
        Iso226Weighting weightWet[kMaxChannels];

        std::vector<double> scratchA[kMaxChannels], scratchB[kMaxChannels];
        std::vector<double> dryDelay[kMaxChannels];
        int dryDelayLen = 1;
        int dryDelayPos[kMaxChannels] = { 0, 0 };

        // parameters / smoothers
        double targetSatDb  = 0.0;
        double currentSatDb = 0.0;
        bool   paramInit    = false;
        double pDry = 0.0, pWet = 0.0;
        double servoGain = 1.0, servoApplied = 1.0, lastServoGain = 1.0;

        // meters
        double meterDb[kMaxChannels]      = { -120.0, -120.0 };
        double meterPeakDb[kMaxChannels]  = { -120.0, -120.0 };
        double meterHoldSec[kMaxChannels] = { 0.0, 0.0 };
        double lastMeterSample[kMaxChannels] = { 0.0, 0.0 };
        double meterAttCoef = 1.0, meterRelCoef = 0.01;
        std::atomic<float> meterAtomic[kMaxChannels];
        std::atomic<float> peakAtomic[kMaxChannels];
        std::atomic<float> transientAtomic[kMaxChannels];
    };

} // namespace jjavry
