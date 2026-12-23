#pragma once

#include <array>
#include <memory>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "PluginProcessor.h"

//==============================================================================
/**
    The editor: "Javry Gold Saturator" - 2U brushed-gold rack faceplate in the
    spirit of the Lavry Gold AD122-96 MX (native design grid 1408 x 704 = 2:1,
    default window 704 x 352, resizable with a locked 2.0 aspect ratio between
    480 x 240 and 2112 x 1056).

    Every drawing primitive and hit-test works in the logical 1408 x 704 design
    coordinates; a single AffineTransform scales them to the current window
    size, so the UI stays pixel-sharp at any scale.

    Resources/panel_bg.png holds all the static photo-real hardware at its
    native 1408 x 704 resolution: gold faceplate, rack ears/slots, black hex
    screws, the drawn portrait sketch, "Master Analog Saturation", the
    "FEEL / GHOOD / MUSIC." logo, "JasonPark", the meter / status / LCD / knob
    bezels with their white print (LED scale, dial 0 / +3 / +6 / +9 / +12) and
    the dark gunmetal rotary knob body.

    Everything live is drawn here on top of that photo:
      - dual 30-segment LED level meters (LEFT / RIGHT): -inf, -55, -50, -45,
        -25, -24, ... -1, 0 dBFS with green -> yellow -> red zones,
        near-instant analog attack (tau 0.3 ms), fast release (20 dB in
        180 ms) and a 0.75 s peak hold, polled at 60 Hz with a lock-free
        atomic transient latch (no missed peaks, no sluggish LED afterglow);
      - 6 status LEDs: 44/88, 48/96, EXT, LOCK, 20+, MAX;
      - green backlit dot-matrix LCD:
            line 1: "SAT: +X.X dB"
            line 2: "48.0kHz 8xOS 64BIT EQ-L"   (sample rate / OS / 64-bit / EQ-loudness)
      - the single SATURATION rotary knob (0.0 .. +12.0 dB): the knob body is
        in the background photo, this editor draws the ivory pointer at the
        exact pointer angle.  The knob is photographed slightly off-axis, so
        every dB value is mapped onto its printed tick (13 measured tick
        directions, 0 dB at 135.9 deg -> +6 dB at 260.7 deg -> +12 dB at
        419.7 deg, atan2 convention).  Drag / mouse wheel to adjust,
        double-click resets to 0.0 dB.  Hovering never moves the pointer or
        highlights anything.
*/
class JavryGoldAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                            private juce::Timer
{
public:
    explicit JavryGoldAudioProcessorEditor (JavryGoldAudioProcessor&);
    ~JavryGoldAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    //==============================================================================
    /** The single rotary knob: the dark gunmetal knob body is part of the
        background photo; this component draws the ivory pointer at the value
        angle (and nothing else - no hover state, no highlight). */
    class KnobSlider final : public juce::Slider
    {
    public:
        KnobSlider();
        void paint (juce::Graphics&) override;
        void mouseEnter (const juce::MouseEvent&) override {}
        void mouseExit  (const juce::MouseEvent&) override {}
        void mouseMove  (const juce::MouseEvent&) override {}

    private:
        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KnobSlider)
    };

    //==============================================================================
    void timerCallback() override;
    void repaintDesign (float x, float y, float w, float h);
    void paintMeterLed (juce::Graphics&, juce::Point<float> centre, juce::Colour colour, float level) const;
    void paintStatusLed (juce::Graphics&, juce::Point<float> centre, juce::Colour colour, float level) const;
    void drawDotText (juce::Graphics&, const juce::String& text, float x0, float y0,
                      float pitchX, float pitchY, float dotW, float dotH, juce::Colour colour) const;
    void paintLcd (juce::Graphics&) const;
    void paintMeters (juce::Graphics&) const;
    void paintStatus (juce::Graphics&) const;

    /** LED meter scale printed on the faceplate (30 segments): segment 0 is the
        "-infinity" LED (lit from -70 dBFS up); segments 1..29 are -55, -50,
        -45, -25, -24, ... -1, 0 dBFS.  UI-side copy (the DSP header keeps its
        own 37-segment Lavry table untouched). */
    static double meterThresholdDb (int seg) noexcept
    {
        static constexpr double tbl[kNumSegs] = {
            -70.0,
            -55.0, -50.0, -45.0,
            -25.0, -24.0, -23.0, -22.0, -21.0, -20.0,
            -19.0, -18.0, -17.0, -16.0, -15.0, -14.0, -13.0, -12.0, -11.0,
            -10.0, -9.0, -8.0, -7.0, -6.0, -5.0, -4.0, -3.0, -2.0, -1.0, 0.0
        };
        return tbl[juce::jlimit (0, kNumSegs - 1, seg)];
    }

    /** 0 = green (-inf .. -11 dB), 1 = yellow (-10 .. -7 dB), 2 = red (-6 .. 0 dB). */
    static int meterZone (int seg) noexcept
    {
        if (seg <= 18) return 0;   // -inf .. -11
        if (seg <= 22) return 1;   // -10 .. -7
        return 2;                  // -6 .. 0
    }

    //==============================================================================
    // Dial: the 13 printed tick directions (0..+12 dB, 1 dB per tick), measured
    // about the knob's top-face centre (kKnobCX, kKnobCY).  atan2 convention:
    // 0 deg = +x (right), 90 deg = down, 180 = left, 270 = up.
    // The knob is photographed slightly off-axis so the ticks are not perfectly
    // evenly spaced; mapping each dB onto its own measured tick keeps the
    // pointer pointing exactly at the printed scale at every setting.
    static constexpr float kDialTickDeg[13] = {
        135.92f, 157.75f, 178.43f, 198.77f, 218.80f, 239.08f, 260.65f,
        283.33f, 307.38f, 334.00f, 362.19f, 391.26f, 419.71f
    };

    static float dialAngleDeg (float db) noexcept
    {
        const float v = juce::jlimit (0.0f, 12.0f, db);
        const int i = juce::jmin (11, (int) v);
        const float f = v - (float) i;
        return kDialTickDeg[i] + (kDialTickDeg[i + 1] - kDialTickDeg[i]) * f;
    }

    float designScale() const noexcept { return (float) getWidth() / (float) kDesignWidth; }

    //==============================================================================
    // Design grid (1408 x 704 = the retouched 2U photo-real faceplate, identical to panel_bg.png)
    static constexpr int   kDesignWidth   = 1408;
    static constexpr int   kDesignHeight  = 704;
    static constexpr int   kDefaultWidth  = 704;         // 0.5x of the design grid
    static constexpr int   kDefaultHeight = 352;

    // ---- 30-segment LED level meter (two rows: LEFT / RIGHT) ----------------
    // measured on the 2U faceplate: first LED centre (507.0, 121.5), pitch 29.664 px
    static constexpr int   kNumSegs  = 30;
    static constexpr float kLedX0    = 507.0f;           // first LED centre
    static constexpr float kLedDx    = 29.664f;          // LED pitch
    static constexpr float kLedY1    = 121.5f;           // LEFT row
    static constexpr float kLedY2    = 228.6f;           // RIGHT row
    static constexpr float kLedR     = 9.4f;             // lens radius
    static constexpr float kMeterX0  = 470.0f;           // repaint region (design px)
    static constexpr float kMeterY0  = 94.0f;
    static constexpr float kMeterW   = 936.0f;
    static constexpr float kMeterH   = 162.0f;

    // ---- 6 status LEDs -------------------------------------------------------
    static constexpr int   kNumStatus = 6;
    static constexpr float kStatusX  = 270.9f;
    static constexpr float kStatusR  = 9.8f;
    static constexpr float kStatusY[kNumStatus] = { 429.25f, 467.75f, 506.25f, 544.75f, 583.25f, 621.75f };
    static constexpr float kStatusX0 = 244.0f;
    static constexpr float kStatusY0 = 402.0f;
    static constexpr float kStatusW  = 54.0f;
    static constexpr float kStatusH  = 248.0f;

    // ---- green backlit dot-matrix LCD (glass interior x 395.8..928.8, y 466.6..581.4) ----
    static constexpr float kLcdX      = 395.8f;
    static constexpr float kLcdY      = 466.6f;
    static constexpr float kLcdW      = 533.0f;
    static constexpr float kLcdH      = 114.8f;
    static constexpr float kL1PitchX  = 5.775f;          // line 1: 12 chars, step 34.65 px / 6 dots
    static constexpr float kL1PitchY  = 6.33f;
    static constexpr float kL1DotW    = 6.0f;
    static constexpr float kL1DotH    = 6.6f;
    static constexpr float kL1Y       = 480.0f;
    static constexpr float kL2PitchX  = 3.433f;          // line 2: 23 chars
    static constexpr float kL2PitchY  = 3.70f;
    static constexpr float kL2DotW    = 4.2f;
    static constexpr float kL2DotH    = 4.0f;
    static constexpr float kL2Y       = 534.0f;

    // ---- single SATURATION rotary knob (photo: top-face centre 1150.5, 551.5) ----
    static constexpr float kKnobCX     = 1150.5f;
    static constexpr float kKnobCY     = 551.5f;
    static constexpr float kKnobRadius = 57.0f;
    static constexpr float kKnobBox    = 120.0f;         // component box around the knob
    static constexpr float kPtrR1      = 23.0f;          // pointer inner end (from hub)
    static constexpr float kPtrR2      = 57.0f;          // pointer outer tip (knob rim)
    static constexpr float kPtrW       = 5.0f;

    // ---- LED ballistics ---------------------------------------------------------
    static constexpr float kLedFallTauSec    = 0.018f;   // residual afterglow (snappy)
    static constexpr float kPeakHoldDrawLevel = 0.92f;   // peak-hold LED brightness

    //==============================================================================
    JavryGoldAudioProcessor& processorRef;
    juce::Image backgroundImage;

    std::unique_ptr<KnobSlider> satKnob;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> satAttachment;
    std::unique_ptr<juce::ComponentBoundsConstrainer> aspectConstrainer;

    // cached live state (updated at 60 Hz)
    std::array<std::array<float, kNumSegs>, 2> ledLit {};
    std::array<std::array<float, kNumSegs>, 2> ledPainted {};
    std::array<float, kNumStatus> statusLit {};
    std::array<float, kNumStatus> statusPainted {};
    juce::String lcdLine1, lcdLine2, lcdLine1Painted, lcdLine2Painted;
    double lastTimerMs = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (JavryGoldAudioProcessorEditor)
};
