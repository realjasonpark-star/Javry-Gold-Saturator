#pragma once

#include <array>
#include <memory>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "PluginProcessor.h"

//==============================================================================
/**
    The editor: "Javry Gold Saturator" - 1U brushed-gold rack faceplate in the
    spirit of the Lavry Gold AD122-96 MX (design grid 2048 x 186, resizable
    with locked aspect ratio).

    Resources/panel_bg.png holds all the static photo-real hardware: gold
    anodised faceplate + rack ears/slots, black hex screws, meter / status /
    knob bezels with their white print, the green backlit LCD glass and the
    dark gunmetal rotary knob.

    Everything live is drawn here on top of that photo:
      - dual 37-segment LED level meters (LEFT / RIGHT): -inf, -55, -50, -45,
        -40, -35, -30 ... -1, 0 dBFS with green -> yellow -> red zones,
        instantaneous attack, 20 dB/s release and a 1.5 s peak hold (soft
        residual glow);
      - 6 status LEDs: 44/88, 48/96, EXT, LOCK, 20+, MAX;
      - green backlit dot-matrix LCD:
            line 1: "SAT: +X.X dB"
            line 2: "48.0kHz 8xOS 64BIT EQ-L"   (sample rate / OS / 64-bit / EQ-loudness)
      - the single SATURATION rotary knob (0.0 .. +12.0 dB): the knob body is
        in the background photo, this editor draws the ivory pointer at the
        exact pointer angle (135 deg = 0.0 dB -> 270 deg = +6 dB -> 405 deg =
        +12.0 dB).  Drag / mouse wheel to adjust, double-click resets to 0.0 dB.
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

    float designScale() const noexcept { return (float) getWidth() / (float) kDesignWidth; }

    //==============================================================================
    // Design grid (2048 x 186 = 1U 19" rack front, identical to panel_bg.png)
    static constexpr int   kDesignWidth   = 2048;
    static constexpr int   kDesignHeight  = 186;
    static constexpr int   kDefaultWidth  = 1536;        // 0.75x of the design grid
    static constexpr int   kDefaultHeight = 139;

    // ---- 37-segment LED level meter (two rows: LEFT / RIGHT) ----------------
    static constexpr int   kNumSegs  = 37;
    static constexpr float kLedX0    = 301.04f;          // first LED centre
    static constexpr float kLedDx    = 21.544f;          // LED pitch
    static constexpr float kLedY1    = 58.54f;           // LEFT row
    static constexpr float kLedY2    = 121.98f;          // RIGHT row
    static constexpr float kLedR     = 6.9f;             // lens radius
    static constexpr float kMeterX0  = 170.0f;           // repaint region (design px)
    static constexpr float kMeterY0  = 31.0f;
    static constexpr float kMeterW   = 924.0f;
    static constexpr float kMeterH   = 116.0f;

    // ---- 6 status LEDs -------------------------------------------------------
    static constexpr int   kNumStatus = 6;
    static constexpr float kStatusX  = 1141.17f;
    static constexpr float kStatusR  = 8.02f;
    static constexpr float kStatusY[kNumStatus] = { 34.46f, 57.56f, 80.67f, 102.20f, 122.96f, 145.47f };
    static constexpr float kStatusX0 = 1115.0f;
    static constexpr float kStatusY0 = 24.0f;
    static constexpr float kStatusW  = 92.0f;
    static constexpr float kStatusH  = 144.0f;

    // ---- green backlit dot-matrix LCD ---------------------------------------
    static constexpr float kLcdX     = 1226.45f;
    static constexpr float kLcdY     = 50.91f;
    static constexpr float kLcdW     = 391.21f;
    static constexpr float kLcdH     = 66.57f;
    static constexpr float kL1Pitch  = 4.2f;
    static constexpr float kL1Dot    = 3.35f;
    static constexpr float kL1Y      = 57.9f;
    static constexpr float kL2Pitch  = 2.5f;
    static constexpr float kL2Dot    = 2.0f;
    static constexpr float kL2Y      = 91.6f;

    // ---- single SATURATION rotary knob --------------------------------------
    static constexpr float kKnobCX     = 1767.3f;
    static constexpr float kKnobCY     = 112.0f;
    static constexpr float kKnobRadius = 42.0f;
    static constexpr float kKnobBox    = 120.0f;        // component box around the knob
    static constexpr float kPtrR1      = 9.0f;
    static constexpr float kPtrR2      = 34.0f;
    static constexpr float kPtrW       = 3.0f;
    static constexpr float kDialMinDeg = 135.0f;        // 0.0 dB (lower-left)
    static constexpr float kDialMaxDeg = 405.0f;        // +12.0 dB (lower-right), 270 deg sweep

    // ---- LED ballistics ---------------------------------------------------------
    static constexpr float kLedFallTauSec    = 0.085f;   // residual afterglow
    static constexpr float kPeakHoldDrawLevel = 0.92f;   // peak-hold LED brightness

    //==============================================================================
    JavryGoldAudioProcessor& processorRef;
    juce::Image backgroundImage;

    std::unique_ptr<KnobSlider> satKnob;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> satAttachment;
    std::unique_ptr<juce::ComponentBoundsConstrainer> aspectConstrainer;

    // cached live state (updated at 30 Hz)
    std::array<std::array<float, kNumSegs>, 2> ledLit {};
    std::array<std::array<float, kNumSegs>, 2> ledPainted {};
    std::array<float, kNumStatus> statusLit {};
    std::array<float, kNumStatus> statusPainted {};
    juce::String lcdLine1, lcdLine2, lcdLine1Painted, lcdLine2Painted;
    double lastTimerMs = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (JavryGoldAudioProcessorEditor)
};
