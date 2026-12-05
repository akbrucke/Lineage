#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "BinaryData.h"
#include <array>
#include <memory>

class LineageLookAndFeel : public juce::LookAndFeel_V4
{
public:
    LineageLookAndFeel();

    static juce::Font getGaramondFont (float height, bool isBold = false);
    static juce::Font getGaramondItalicFont (float height, bool isBold = false);
    static juce::Font getInterFont (float height, bool isBold = false);
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
    juce::Font getPopupMenuFont() override;

    void drawComboBox (juce::Graphics& g, int width, int height, bool isButtonDown,
                       int buttonX, int buttonY, int buttonW, int buttonH,
                       juce::ComboBox& box) override;

    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override;

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& button,
                           bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;

    void drawButtonBackground (juce::Graphics& g, juce::Button& button,
                               const juce::Colour& backgroundColour,
                               bool shouldDrawButtonAsHighlighted,
                               bool shouldDrawButtonAsDown) override;

    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                            float sliderPosProportional, float rotaryStartAngle,
                            float rotaryEndAngle, juce::Slider& slider) override;
};

class LineageAudioProcessorEditor : public juce::AudioProcessorEditor,
                                    private juce::Timer
{
public:
    explicit LineageAudioProcessorEditor (LineageAudioProcessor&);
    ~LineageAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    // 128-frame Blender filmstrip rotary knob with Inverness vector fallback & editable readout
    class BlenderFilmstripKnob : public juce::Component
    {
    public:
        BlenderFilmstripKnob (juce::AudioProcessorValueTreeState& apvts,
                              const juce::String& paramID,
                              const juce::String& labelText,
                              const juce::String& unitText,
                              juce::Colour accentColour,
                              bool isLargeTier);

        void resized() override;
        void paint (juce::Graphics&) override {}

    private:
        class FilmstripSlider : public juce::Slider
        {
        public:
            FilmstripSlider()
            {
                setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
                setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
                setRotaryParameters (juce::MathConstants<float>::pi * 1.25f,
                                     juce::MathConstants<float>::pi * 2.75f,
                                     true);
            }
        };

        void updateValueText();

        FilmstripSlider slider;
        juce::Label nameLabel;
        juce::Label valueLabel;
        juce::String unit;
        bool largeTier = false;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    // Inverness-style recessed screen GR trace with click-to-toggle -6 dB / -12 dB range
    class GrTraceDisplay : public juce::Component
    {
    public:
        GrTraceDisplay();

        void pushSample (float totalGrDb, float sustainGrDb);
        void paint (juce::Graphics& g) override;
        void mouseDown (const juce::MouseEvent&) override;

    private:
        static constexpr int bufferSize = 260;
        std::array<float, bufferSize> totalHistory {};
        std::array<float, bufferSize> sustainHistory {};
        int writeIdx = 0;
        float smoothTotalDb = 0.0f;
        bool expanded12Db = true; // false = 0 to -6 dB, true = 0 to -12 dB
    };

    // Calibrated 0 to -36 dBTP stereo meters + LUFS-S bar with user-definable Min/Max target zone
    class CalibratedMeterPanel : public juce::Component
    {
    public:
        CalibratedMeterPanel();

        void updateReadings (float inTpDb, float outTpDb, float momLufs, float stLufs);
        void paint (juce::Graphics& g) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent& e) override;

    private:
        void drawVerticalTpBar (juce::Graphics& g, juce::Rectangle<float> bounds,
                                float currentDb, float holdDb, const juce::String& tag,
                                bool isLoudnessBar = false);

        float inTp   = -100.0f;
        float outTp  = -100.0f;
        float inHold = -100.0f;
        float outHold = -100.0f;
        int   inHoldTicks  = 0;
        int   outHoldTicks = 0;

        float momentaryLufs = -100.0f;
        float shortTermLufs = -100.0f;

        // User-definable LUFS target range
        float targetMinLufs = -7.0f;
        float targetMaxLufs = -5.5f;

        juce::Label targetMinLabel;
        juce::Label targetMaxLabel;
        juce::TextButton presetStreamBtn { "-14" };
        juce::TextButton presetMetalBtn  { "-8" };
        juce::TextButton presetLoudBtn   { "-6" };
    };

    void drawLogo (juce::Graphics& g, juce::Rectangle<int> area);
    void refreshPresetComboBox();
    void showSavePresetDialog();

    LineageAudioProcessor& audioProcessor;
    LineageLookAndFeel lineageLnf;

    juce::Image faceplateImage;

    // Header / Preset Controls
    juce::TextButton prevPresetBtn { "<" };
    juce::ComboBox   presetCombo;
    juce::TextButton nextPresetBtn { ">" };
    juce::TextButton savePresetBtn { "SAVE" };
    juce::TextButton delPresetBtn  { "DEL" };

    // Inverness-style LED Toggle Buttons
    juce::ToggleButton transientSoloBtn { "TRANSIENT SOLO" };
    juce::ToggleButton codecModeBtn     { "OPUS 128k" };

    // Primary Knobs (Large 128-frame Blender strip)
    BlenderFilmstripKnob inputGainKnob;
    BlenderFilmstripKnob ceilingKnob;

    // Separation & Ballistics Knobs (Small 128-frame Blender strip)
    BlenderFilmstripKnob transientSplitKnob;
    BlenderFilmstripKnob transientReleaseKnob;
    BlenderFilmstripKnob programReleaseKnob;

    // Metering & Trace Components
    GrTraceDisplay grTrace;
    CalibratedMeterPanel meterPanel;

    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::unique_ptr<ButtonAttachment> transientSoloAttach;
    std::unique_ptr<ButtonAttachment> codecModeAttach;

    // Card layout bounds
    juce::Rectangle<int> headerBounds;
    juce::Rectangle<int> mainStageCard;
    juce::Rectangle<int> ballisticsCard;
    juce::Rectangle<int> meterCard;

    juce::Rectangle<int> ditherCard;
    juce::TextButton ditherOffBtn    { "OFF" };
    juce::TextButton dither24Btn     { "24B" };
    juce::TextButton dither16Btn     { "16B" };
    juce::TextButton dither16NsBtn   { "16B NS" };
    std::unique_ptr<juce::ParameterAttachment> ditherParamAttach;
    void updateDitherButtonStates (int modeIndex);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LineageAudioProcessorEditor)
};