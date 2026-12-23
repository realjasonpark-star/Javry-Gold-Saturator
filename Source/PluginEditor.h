#pragma once

#include <array>
#include <memory>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "PluginProcessor.h"

//==============================================================================
/**
    The editor: "Javry Gold Saturator" - 1U brushed-gold rack faceplate in the
    spirit of the Lavry Gold AD122-96 MX (design grid 2048 x 256, resizable
    with locked aspect ratio).

    Resources/panel_bg.png holds all the static photo-real hardware: gold
    anodised faceplate + rack ears/slots, black hex screws, meter / status /
    knob bezels with their white print, the green backlit LCD glass and the
    dark gunmetal rotary knob.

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
        exact pointer angle (photo tick marks: 0 dB = 129.3 deg -> +6 dB =
        270.0 deg (top tick) -> +12.0 dB = 411.3 deg, 13 ticks = 1 dB each).
        Drag / mouse wheel to adjust, double-click resets to 0.0 dB.
        Hovering never moves the pointer or highlights anything.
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
                      float pitch, float dot, juce::Colour colour) const;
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

    float designScale() const noexcept { return (float) getWidth() / (float) kDesignWidth; }

    //==============================================================================
    // Design grid (2048 x 256 = the retouched photo-real faceplate, identical to panel_bg.png)
    static constexpr int   kDesignWidth   = 2048;
    static constexpr int   kDesignHeight  = 256;
    static constexpr int   kDefaultWidth  = 1536;        // 0.75x of the design grid
    static constexpr int   kDefaultHeight = 192;

    // ---- 30-segment LED level meter (two rows: LEFT / RIGHT) ----------------
    // measured on the signature faceplate: first LED centre (452.3, 90.2), pitch 21.467 px
    static constexpr int   kNumSegs  = 30;
    static constexpr float kLedX0    = 452.3f;           // first LED centre
    static constexpr float kLedDx    = 21.467f;          // LED pitch
    static constexpr float kLedY1    = 90.2f;            // LEFT row
    static constexpr float kLedY2    = 167.6f;           // RIGHT row
    static constexpr float kLedR     = 7.6f;             // lens radius
    static constexpr float kMeterX0  = 424.0f;           // repaint region (design px)
    static constexpr float kMeterY0  = 68.0f;
    static constexpr float kMeterW   = 680.0f;
    static constexpr float kMeterH   = 120.0f;

    // ---- 6 status LEDs -------------------------------------------------------
    static constexpr int   kNumStatus = 6;
    static constexpr float kStatusX  = 1141.5f;
    static constexpr float kStatusR  = 7.2f;
    static constexpr float kStatusY[kNumStatus] = { 57.5f, 85.5f, 113.5f, 140.5f, 168.5f, 196.5f };
    static constexpr float kStatusX0 = 1118.0f;
    static constexpr float kStatusY0 = 34.0f;
    static constexpr float kStatusW  = 48.0f;
    static constexpr float kStatusH  = 184.0f;

    // ---- green backlit dot-matrix LCD (glass interior x 1232..1609, y 85..160) ----
    static constexpr float kLcdX     = 1232.0f;
    static constexpr float kLcdY     = 84.0f;
    static constexpr float kLcdW     = 379.0f;
    static constexpr float kLcdH     = 78.0f;
    static constexpr float kL1Pitch  = 4.15f;
    static constexpr float kL1Dot    = 3.55f;
    static constexpr float kL1Y      = 95.0f;
    static constexpr float kL2Pitch  = 2.5f;
    static constexpr float kL2Dot    = 2.15f;
    static constexpr float kL2Y      = 132.8f;

    // ---- single SATURATION rotary knob (photo: centre 1767.0, 143.7) --------
    static constexpr float kKnobCX     = 1767.0f;
    static constexpr float kKnobCY     = 143.7f;
    static constexpr float kKnobRadius = 52.5f;
    static constexpr float kKnobBox    = 120.0f;        // component box around the knob
    static constexpr float kPtrR1      = 9.5f;
    static constexpr float kPtrR2      = 34.0f;
    static constexpr float kPtrW       = 3.2f;
    static constexpr float kDialMinDeg = 129.1f;        // 0.0 dB (lower-left, tick 0)
    static constexpr float kDialMaxDeg = 411.2f;        // +12.0 dB (lower-right, tick 12), 282.1 deg sweep
                                                        // 13 photo ticks = 1 dB each, +6 dB at 270 deg (top)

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
