#include "PluginEditor.h"
#include <cmath>

namespace LineagePalette
{
    // Option A: Warm Espresso / Roasted Umber Chassis & Cards
    const juce::Colour fallbackBgGreen   = juce::Colour::fromString ("FF1E1916"); // Deep roasted umber chassis
    const juce::Colour cardEmeraldBlack  = juce::Colour::fromString ("FF120E0C"); // Dark espresso-black section cards
    const juce::Colour bezelBlack        = juce::Colour::fromString ("FF16110E"); // Controls & dropdowns
    const juce::Colour screenBlack       = juce::Colour::fromString ("FF090706"); // Recessed GR display well
    const juce::Colour pureBlack         = juce::Colour::fromString ("FF000000"); // Crisp black card outlines
    const juce::Colour borderDark        = juce::Colour::fromString ("FF2B221D");
    const juce::Colour gridDark          = juce::Colour::fromString ("FF1A1411");

    // User Palette: Tiger Flame, Amber Earth, Jasmine
    const juce::Colour tigerFlame        = juce::Colour::fromString ("FFFE5D26"); // High-impact trace, LEDs & peak ceiling
    const juce::Colour amberEarth        = juce::Colour::fromString ("FFDF8B16"); // Bloom halo & sustain trace
    const juce::Colour jasmine           = juce::Colour::fromString ("FFF4D67C"); // Primary Inter typography & meter base

    // Typography hierarchy built around Jasmine
    const juce::Colour silverText        = jasmine;                                // Primary labels & section headers
    const juce::Colour silverBright      = juce::Colour::fromString ("FFFAF0CA"); // Highlighted values & brand title
    const juce::Colour silverMuted       = jasmine.withAlpha (0.68f);              // Secondary scale ticks & inactive toggles

    // Mapped component accents
    const juce::Colour warmYellow        = tigerFlame;
    const juce::Colour warmAmber         = amberEarth;
    const juce::Colour sustainEmerald    = amberEarth;
    const juce::Colour meterGreen        = jasmine;
    const juce::Colour meterRed          = tigerFlame;

    juce::Image loadOptionalBinaryImage (const char* resourceName)
    {
        int dataSize = 0;
        if (const char* data = BinaryData::getNamedResource (resourceName, dataSize))
            return juce::ImageFileFormat::loadFrom (data, static_cast<size_t> (dataSize));
        return {};
    }
}

juce::Font LineageLookAndFeel::getTextButtonFont (juce::TextButton&, int buttonHeight)
{
    return getInterFont (juce::jmin (11.5f, static_cast<float> (buttonHeight) * 0.58f), true);
}

juce::Font LineageLookAndFeel::getPopupMenuFont()
{
    return getInterFont (12.0f, false);
}

//==============================================================================
// LineageLookAndFeel (Inverness hardware styling + Silver Inter typography)
//==============================================================================
juce::Font LineageLookAndFeel::getGaramondFont (float height, bool isBold)
{
    static const juce::Typeface::Ptr tf = juce::Typeface::createSystemTypefaceFor (
        BinaryData::EBGaramond_ttf, BinaryData::EBGaramond_ttfSize);

    auto options = juce::FontOptions (tf).withHeight (height);
    if (isBold)
        options = options.withStyle ("Bold");
    return juce::Font (options);
}

juce::Font LineageLookAndFeel::getGaramondItalicFont (float height, bool isBold)
{
    static const juce::Typeface::Ptr tf = juce::Typeface::createSystemTypefaceFor (
        BinaryData::EBGaramondItalic_ttf, BinaryData::EBGaramondItalic_ttfSize);

    auto options = juce::FontOptions (tf).withHeight (height);
    if (isBold)
        options = options.withStyle ("Bold");
    return juce::Font (options);
}

juce::Font LineageLookAndFeel::getInterFont (float height, bool isBold)
{
    static const juce::Typeface::Ptr tf = juce::Typeface::createSystemTypefaceFor (
        BinaryData::Inter_ttf, BinaryData::Inter_ttfSize);

    auto options = juce::FontOptions (tf).withHeight (height);
    if (isBold)
        options = options.withStyle ("Bold");
    return juce::Font (options);
}

LineageLookAndFeel::LineageLookAndFeel()
{
    setColour (juce::Label::textColourId, LineagePalette::silverText);
    setColour (juce::TextEditor::backgroundColourId, LineagePalette::bezelBlack);
    setColour (juce::TextEditor::textColourId, LineagePalette::silverBright);
    setColour (juce::TextEditor::outlineColourId, LineagePalette::silverText);
    setColour (juce::PopupMenu::backgroundColourId, LineagePalette::bezelBlack);
    setColour (juce::PopupMenu::textColourId, LineagePalette::silverText);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, LineagePalette::cardEmeraldBlack);
    setColour (juce::PopupMenu::highlightedTextColourId, LineagePalette::silverBright);
}

void LineageLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                                           float sliderPos, float rotaryStartAngle,
                                           float rotaryEndAngle, juce::Slider& slider)
{
    const float radius  = std::min (width, height) * 0.5f - 6.0f;
    const float centreX = x + width * 0.5f;
    const float centreY = y + height * 0.5f;
    const float angle   = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

    const auto accent = slider.findColour (juce::Slider::rotarySliderFillColourId);

    // Outer subtle drop shadow ring
    g.setColour (LineagePalette::screenBlack.withAlpha (0.72f));
    g.fillEllipse (centreX - radius + 2.0f, centreY - radius + 4.0f,
                   (radius - 2.0f) * 2.0f, (radius - 2.0f) * 2.0f);

    // Matte black Bakelite-style knob body
    g.setColour (LineagePalette::bezelBlack);
    g.fillEllipse (centreX - radius + 4.0f, centreY - radius + 4.0f,
                   (radius - 4.0f) * 2.0f, (radius - 4.0f) * 2.0f);

    // Inner rim highlight
    g.setColour (LineagePalette::jasmine.withAlpha (0.14f));
    g.drawEllipse (centreX - radius + 4.5f, centreY - radius + 4.5f,
                   (radius - 4.5f) * 2.0f, (radius - 4.5f) * 2.0f, 1.0f);

    // Background track arc
    juce::Path bgArc;
    bgArc.addCentredArc (centreX, centreY, radius, radius, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
    g.setColour (LineagePalette::screenBlack.withAlpha (0.85f));
    g.strokePath (bgArc, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Active value arc
    if (slider.isEnabled())
    {
        juce::Path valArc;
        valArc.addCentredArc (centreX, centreY, radius, radius, 0.0f, rotaryStartAngle, angle, true);
        g.setColour (accent);
        g.strokePath (valArc, juce::PathStrokeType (3.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // Jasmine indicator line
    juce::Path pointer;
    const float innerR = radius * 0.30f;
    const float outerR = radius - 4.5f;
    pointer.startNewSubPath (centreX + innerR * std::sin (angle), centreY - innerR * std::cos (angle));
    pointer.lineTo          (centreX + outerR * std::sin (angle), centreY - outerR * std::cos (angle));

    g.setColour (LineagePalette::silverBright);
    g.strokePath (pointer, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void LineageLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool,
                                       int, int, int, int, juce::ComboBox& box)
{
    auto bounds = juce::Rectangle<int> (0, 0, width, height).toFloat().reduced (0.5f);
    g.setColour (LineagePalette::bezelBlack);
    g.fillRoundedRectangle (bounds, 5.0f);

    g.setColour (box.hasKeyboardFocus (true) ? LineagePalette::warmYellow
                                             : LineagePalette::silverText.withAlpha (0.28f));
    g.drawRoundedRectangle (bounds, 5.0f, 1.1f);

    const float arrowX = width - 13.0f;
    const float arrowY = height * 0.5f;
    juce::Path p;
    p.startNewSubPath (arrowX - 3.5f, arrowY - 1.5f);
    p.lineTo          (arrowX,        arrowY + 2.0f);
    p.lineTo          (arrowX + 3.5f, arrowY - 1.5f);
    g.setColour (LineagePalette::silverMuted);
    g.strokePath (p, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void LineageLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (8, 0, box.getWidth() - 24, box.getHeight());
    label.setFont (getInterFont (11.5f, true));
    label.setColour (juce::Label::textColourId, LineagePalette::silverBright);
    label.setJustificationType (juce::Justification::centredLeft);
}

void LineageLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& button,
                                           bool shouldDrawButtonAsHighlighted, bool)
{
    auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = button.getToggleState();

    g.setColour (on ? LineagePalette::bezelBlack : LineagePalette::bezelBlack.withAlpha (0.78f));
    g.fillRoundedRectangle (bounds, 5.0f);

    g.setColour (on ? LineagePalette::warmYellow
                    : (shouldDrawButtonAsHighlighted ? LineagePalette::silverText.withAlpha (0.55f)
                                                     : LineagePalette::silverText.withAlpha (0.25f)));
    g.drawRoundedRectangle (bounds, 5.0f, on ? 1.4f : 1.0f);

    // Inverness-style LED dot on left side
    const float ledR = 3.0f;
    const float ledX = bounds.getX() + 10.0f;
    const float ledY = bounds.getCentreY();
    if (on)
    {
        g.setColour (LineagePalette::warmYellow.withAlpha (0.35f));
        g.fillEllipse (ledX - 5.5f, ledY - 5.5f, 11.0f, 11.0f);
        g.setColour (LineagePalette::warmYellow);
    }
    else
    {
        g.setColour (LineagePalette::silverMuted.withAlpha (0.35f));
    }
    g.fillEllipse (ledX - ledR, ledY - ledR, ledR * 2.0f, ledR * 2.0f);

    g.setColour (on ? LineagePalette::silverBright : LineagePalette::silverMuted);
    g.setFont (getInterFont (10.0f, true));
    g.drawText (button.getButtonText(), bounds.withTrimmedLeft (14.0f), juce::Justification::centred);
}

void LineageLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button,
                                               const juce::Colour&,
                                               bool shouldDrawButtonAsHighlighted,
                                               bool shouldDrawButtonAsDown)
{
    auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
    const bool toggled = button.getToggleState();

    g.setColour ((shouldDrawButtonAsDown || toggled) ? LineagePalette::cardEmeraldBlack
                                                     : LineagePalette::bezelBlack);
    g.fillRoundedRectangle (bounds, 4.5f);

    g.setColour (toggled ? LineagePalette::tigerFlame
                         : (shouldDrawButtonAsHighlighted ? LineagePalette::silverText.withAlpha (0.55f)
                                                          : LineagePalette::silverText.withAlpha (0.26f)));
    g.drawRoundedRectangle (bounds, 4.5f, toggled ? 1.4f : 1.0f);
}

LineageAudioProcessorEditor::BlenderFilmstripKnob::BlenderFilmstripKnob (
    juce::AudioProcessorValueTreeState& apvts,
    const juce::String& paramID,
    const juce::String& labelText,
    const juce::String& unitText,
    juce::Colour accentColour,
    bool isLargeTier)
    : unit (unitText),
      largeTier (isLargeTier)
{
    slider.setColour (juce::Slider::rotarySliderFillColourId, accentColour);
    slider.setMouseDragSensitivity (largeTier ? 190 : 155);
    slider.onValueChange = [this] { updateValueText(); };
    addAndMakeVisible (slider);

    const float nameSize = largeTier ? 12.5f : 11.0f;
    const float valSize  = largeTier ? 12.5f : 11.5f;

    nameLabel.setText (labelText, juce::dontSendNotification);
    nameLabel.setJustificationType (juce::Justification::centred);
    nameLabel.setFont (LineageLookAndFeel::getInterFont (nameSize, true));
    nameLabel.setColour (juce::Label::textColourId, LineagePalette::silverText);
    addAndMakeVisible (nameLabel);

    valueLabel.setJustificationType (juce::Justification::centred);
    valueLabel.setFont (LineageLookAndFeel::getInterFont (valSize, false));
    valueLabel.setColour (juce::Label::textColourId, LineagePalette::silverBright);
    valueLabel.setEditable (false, true, false);
    valueLabel.onTextChange = [this]
    {
        const double typed = valueLabel.getText().getDoubleValue();
        slider.setValue (typed, juce::sendNotificationSync);
        updateValueText();
    };
    addAndMakeVisible (valueLabel);

    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, paramID, slider);
    updateValueText();
}

void LineageAudioProcessorEditor::BlenderFilmstripKnob::updateValueText()
{
    const double val = slider.getValue();

    int decimals = 1;
    if (unit == "dB" || unit == "dBTP")
        decimals = 2;
    else if (unit == "ms" && val >= 20.0)
        decimals = 0;

    juce::String prefix = (unit == "dB" && val > 0.005) ? "+" : "";
    valueLabel.setText (prefix + juce::String (val, decimals) + " " + unit, juce::dontSendNotification);
}

void LineageAudioProcessorEditor::BlenderFilmstripKnob::resized()
{
    auto b = getLocalBounds();
    const int labelH = largeTier ? 16 : 14;
    constexpr int dialGap = 6; // 6 px breathing room above and below the dial arc

    // Inside drawRotarySlider, the outer arc sits 6 px inside slider's bounds,
    // so adding (dialGap * 2) to the stack height leaves an exact 6 px visual gap
    const int maxDialSide = std::max (36, b.getHeight() - (labelH * 2) - (dialGap * 2) + 12);
    const int dialSide    = std::min (b.getWidth(), maxDialSide);

    const int totalStackH = dialSide + (labelH * 2) + (dialGap * 2) - 12;
    auto stack = b.withSizeKeepingCentre (b.getWidth(), std::min (b.getHeight(), totalStackH));

    nameLabel.setBounds  (stack.removeFromTop (labelH));
    valueLabel.setBounds (stack.removeFromBottom (labelH));

    slider.setBounds (stack.expanded (0, 6).withSizeKeepingCentre (dialSide, dialSide));
}

//==============================================================================
// GrTraceDisplay (Inverness recessed screen + click-to-toggle -6 / -12 dB)
//==============================================================================
LineageAudioProcessorEditor::GrTraceDisplay::GrTraceDisplay()
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void LineageAudioProcessorEditor::GrTraceDisplay::pushSample (float totalGrDb, float sustainGrDb)
{
    const float raw = std::max (0.0f, totalGrDb);
    smoothTotalDb = (raw > smoothTotalDb) ? (smoothTotalDb * 0.35f + raw * 0.65f)
                                          : (smoothTotalDb * 0.82f + raw * 0.18f);

    totalHistory[writeIdx]   = raw;
    sustainHistory[writeIdx] = std::max (0.0f, sustainGrDb);
    writeIdx = (writeIdx + 1) % bufferSize;
}

void LineageAudioProcessorEditor::GrTraceDisplay::mouseDown (const juce::MouseEvent&)
{
    expanded12Db = ! expanded12Db;
    repaint();
}

void LineageAudioProcessorEditor::GrTraceDisplay::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();

    // Matte black Inverness display housing
    g.setColour (LineagePalette::screenBlack);
    g.fillRoundedRectangle (b, 9.0f);

    const float maxRangeDb    = expanded12Db ? 12.0f : 6.0f;
    const float grNorm        = juce::jlimit (0.0f, 1.0f, smoothTotalDb / maxRangeDb);
    const float glowIntensity = juce::jlimit (0.10f, 1.0f, 0.16f + grNorm * 0.84f);

    // Outer chassis bezel glow
    g.setColour (LineagePalette::warmYellow.withAlpha (glowIntensity * 0.22f));
    g.drawRoundedRectangle (b.expanded (1.5f), 10.5f, 3.0f);

    g.setColour (LineagePalette::borderDark.interpolatedWith (LineagePalette::warmYellow, glowIntensity * 0.50f));
    g.drawRoundedRectangle (b, 9.0f, 1.3f);

    auto plot = b.reduced (14.0f, 20.0f);

    // Ambient warm radial glow inside the screen
    juce::ColourGradient ambientGlow (
        LineagePalette::warmYellow.withAlpha (glowIntensity * 0.20f),
        plot.getCentreX(), plot.getY() + plot.getHeight() * 0.28f,
        LineagePalette::screenBlack.withAlpha (0.0f),
        plot.getCentreX(), plot.getBottom(),
        true);
    g.setGradientFill (ambientGlow);
    g.fillRoundedRectangle (plot, 4.0f);

    // Gridlines (0, -1.5, -3, -4.5, -6 dB OR 0, -3, -6, -9, -12 dB)
    const float stepDb = expanded12Db ? 3.0f : 1.5f;
    g.setFont (LineageLookAndFeel::getInterFont (9.0f, false));

    for (float db = 0.0f; db <= maxRangeDb + 0.01f; db += stepDb)
    {
        const float y = plot.getY() + (db / maxRangeDb) * plot.getHeight();
        g.setColour (db == 0.0f ? LineagePalette::silverText.withAlpha (0.30f) : LineagePalette::gridDark);
        g.drawHorizontalLine (static_cast<int> (std::round (y)), plot.getX(), plot.getRight());

        if (db > 0.01f)
        {
            g.setColour (LineagePalette::silverMuted.withAlpha (0.68f));
            const juce::String txt = "-" + juce::String (db, expanded12Db ? 0 : 1);
            g.drawText (txt,
                        static_cast<int> (plot.getRight() - 28.0f),
                        static_cast<int> (y - 6.0f),
                        26, 12,
                        juce::Justification::centredRight);
        }
    }

    // Build scrolling Gain Reduction trail path
    juce::Path trailPath;
    juce::Path fillPath;
    juce::Path sustainPath;
    const float topY = plot.getY();
    fillPath.startNewSubPath (plot.getX(), topY);

    for (int i = 0; i < bufferSize; ++i)
    {
        const int idx = (writeIdx + i) % bufferSize;
        const float totDb  = juce::jlimit (0.0f, maxRangeDb, totalHistory[idx]);
        const float sustDb = juce::jlimit (0.0f, maxRangeDb, sustainHistory[idx]);
        const float normX  = static_cast<float> (i) / static_cast<float> (bufferSize - 1);
        const float px     = plot.getX() + normX * plot.getWidth();
        const float pyTot  = topY + (totDb  / maxRangeDb) * plot.getHeight();
        const float pySust = topY + (sustDb / maxRangeDb) * plot.getHeight();

        if (i == 0)
        {
            trailPath.startNewSubPath (px, pyTot);
            sustainPath.startNewSubPath (px, pySust);
        }
        else
        {
            trailPath.lineTo (px, pyTot);
            sustainPath.lineTo (px, pySust);
        }

        fillPath.lineTo (px, pyTot);
    }

    fillPath.lineTo (plot.getRight(), topY);
    fillPath.closeSubPath();

    // Warm yellow under-fill gradient
    juce::ColourGradient trailFill (
        LineagePalette::warmYellow.withAlpha (0.14f + glowIntensity * 0.26f),
        plot.getCentreX(), topY,
        LineagePalette::warmAmber.withAlpha (0.02f),
        plot.getCentreX(), plot.getBottom(),
        false);
    g.setGradientFill (trailFill);
    g.fillPath (fillPath);

    // Subtle sustain-stage floor trace
    g.setColour (LineagePalette::sustainEmerald.withAlpha (0.65f));
    g.strokePath (sustainPath, juce::PathStrokeType (1.2f,
                                                     juce::PathStrokeType::curved,
                                                     juce::PathStrokeType::rounded));

    // Multi-layered Inverness warm yellow bloom around total GR trace
    g.setColour (LineagePalette::warmAmber.withAlpha (glowIntensity * 0.34f));
    g.strokePath (trailPath, juce::PathStrokeType (6.0f + glowIntensity * 4.0f,
                                                   juce::PathStrokeType::curved,
                                                   juce::PathStrokeType::rounded));

    g.setColour (LineagePalette::warmYellow.withAlpha (0.60f + glowIntensity * 0.40f));
    g.strokePath (trailPath, juce::PathStrokeType (2.1f,
                                                   juce::PathStrokeType::curved,
                                                   juce::PathStrokeType::rounded));

    // Leading edge hot-spot dot
    const float latestDb = juce::jlimit (0.0f, maxRangeDb,
                                         totalHistory[(writeIdx + bufferSize - 1) % bufferSize]);
    const float headX = plot.getRight();
    const float headY = topY + (latestDb / maxRangeDb) * plot.getHeight();

    g.setColour (LineagePalette::warmYellow.withAlpha (glowIntensity * 0.45f));
    g.fillEllipse (headX - 7.0f, headY - 7.0f, 14.0f, 14.0f);
    g.setColour (LineagePalette::silverBright);
    g.fillEllipse (headX - 2.3f, headY - 2.3f, 4.6f, 4.6f);

    // Header title, clickable scale indicator, & live dB readout
    g.setColour (LineagePalette::silverText);
    g.setFont (LineageLookAndFeel::getInterFont (10.0f, true));
    const juce::String titleWithScale = expanded12Db
        ? "GAIN REDUCTION  [0 to -12 dB]"
        : "GAIN REDUCTION  [0 to -6 dB]";
    g.drawText (titleWithScale, b.reduced (12.0f, 5.0f).removeFromTop (14.0f), juce::Justification::centredLeft);

    g.setColour (LineagePalette::warmYellow.interpolatedWith (LineagePalette::silverBright, 0.35f));
    const juce::String grText = (smoothTotalDb < 0.05f) ? "0.0 dB" : ("-" + juce::String (smoothTotalDb, 1) + " dB");
    g.drawText (grText, b.reduced (12.0f, 5.0f).removeFromTop (14.0f), juce::Justification::centredRight);
}

//==============================================================================
// CalibratedMeterPanel (Fixed 0 to -36 dBTP ballistics + Target Min/Max LUFS)
//==============================================================================
LineageAudioProcessorEditor::CalibratedMeterPanel::CalibratedMeterPanel()
{
    auto styleEditLabel = [this] (juce::Label& lbl, float initialVal)
    {
        lbl.setEditable (true, true, false);
        lbl.setJustificationType (juce::Justification::centred);
        lbl.setColour (juce::Label::backgroundColourId, LineagePalette::screenBlack);
        lbl.setColour (juce::Label::outlineColourId, LineagePalette::silverText.withAlpha (0.28f));
        lbl.setColour (juce::Label::textColourId, LineagePalette::silverBright);
        lbl.setColour (juce::Label::textWhenEditingColourId, LineagePalette::silverBright);
        lbl.setFont (LineageLookAndFeel::getInterFont (11.0f, true));
        lbl.setText (juce::String (initialVal, 1), juce::dontSendNotification);
        addAndMakeVisible (lbl);
    };

    styleEditLabel (targetMinLabel, targetMinLufs);
    styleEditLabel (targetMaxLabel, targetMaxLufs);

    targetMinLabel.onTextChange = [this]
    {
        targetMinLufs = juce::jlimit (-36.0f, 0.0f, targetMinLabel.getText().getFloatValue());
        if (targetMinLufs > targetMaxLufs)
            std::swap (targetMinLufs, targetMaxLufs);
        targetMinLabel.setText (juce::String (targetMinLufs, 1), juce::dontSendNotification);
        targetMaxLabel.setText (juce::String (targetMaxLufs, 1), juce::dontSendNotification);
        repaint();
    };

    targetMaxLabel.onTextChange = [this]
    {
        targetMaxLufs = juce::jlimit (-36.0f, 0.0f, targetMaxLabel.getText().getFloatValue());
        if (targetMinLufs > targetMaxLufs)
            std::swap (targetMinLufs, targetMaxLufs);
        targetMinLabel.setText (juce::String (targetMinLufs, 1), juce::dontSendNotification);
        targetMaxLabel.setText (juce::String (targetMaxLufs, 1), juce::dontSendNotification);
        repaint();
    };

    auto configureQuickPreset = [this] (juce::TextButton& btn, float minVal, float maxVal)
    {
        btn.setColour (juce::TextButton::textColourOffId, LineagePalette::silverText);
        btn.onClick = [this, minVal, maxVal]
        {
            targetMinLufs = minVal;
            targetMaxLufs = maxVal;
            targetMinLabel.setText (juce::String (targetMinLufs, 1), juce::dontSendNotification);
            targetMaxLabel.setText (juce::String (targetMaxLufs, 1), juce::dontSendNotification);
            repaint();
        };
        addAndMakeVisible (btn);
    };

    configureQuickPreset (presetStreamBtn, -15.0f, -13.5f);
    configureQuickPreset (presetMetalBtn,  -9.5f,  -7.5f);
    configureQuickPreset (presetLoudBtn,   -7.0f,  -5.5f);
}

void LineageAudioProcessorEditor::CalibratedMeterPanel::updateReadings (float inTpDb,
                                                                        float outTpDb,
                                                                        float momLufs,
                                                                        float stLufs)
{
    const float prevIn  = inTp;
    const float prevOut = outTp;
    const float prevSt  = shortTermLufs;

    inTp  = (inTpDb >= inTp)   ? inTpDb  : std::max (inTpDb,  inTp  - 0.65f);
    outTp = (outTpDb >= outTp) ? outTpDb : std::max (outTpDb, outTp - 0.65f);

    if (inTp >= inHold) { inHold = inTp; inHoldTicks = 90; }
    else if (--inHoldTicks <= 0) { inHold = std::max (inTp, inHold - 0.35f); }

    if (outTp >= outHold) { outHold = outTp; outHoldTicks = 90; }
    else if (--outHoldTicks <= 0) { outHold = std::max (outTp, outHold - 0.35f); }

    momentaryLufs = momLufs;
    shortTermLufs = stLufs;

    // Avoid 30 Hz repaints when playback is stopped and meters have settled
    if (std::abs (inTp - prevIn) > 0.02f
        || std::abs (outTp - prevOut) > 0.02f
        || std::abs (shortTermLufs - prevSt) > 0.05f
        || inHoldTicks == 0
        || outHoldTicks == 0)
    {
        repaint();
    }
}
void LineageAudioProcessorEditor::CalibratedMeterPanel::mouseDown (const juce::MouseEvent& e)
{
    if (e.y < getHeight() - 105)
    {
        inHold  = inTp;
        outHold = outTp;
        repaint();
    }
}

void LineageAudioProcessorEditor::CalibratedMeterPanel::resized()
{
    auto area = getLocalBounds().reduced (12, 10);
    auto footer = area.removeFromBottom (46);

    auto presetRow = footer.removeFromBottom (20);
    const int btnW = (presetRow.getWidth() - 8) / 3;
    presetStreamBtn.setBounds (presetRow.removeFromLeft (btnW));
    presetRow.removeFromLeft (4);
    presetMetalBtn.setBounds (presetRow.removeFromLeft (btnW));
    presetRow.removeFromLeft (4);
    presetLoudBtn.setBounds (presetRow);

    footer.removeFromBottom (4);
    auto rangeRow = footer.removeFromBottom (20);
    const int boxW = (rangeRow.getWidth() - 18) / 2;
    targetMinLabel.setBounds (rangeRow.removeFromLeft (boxW));
    rangeRow.removeFromLeft (18);
    targetMaxLabel.setBounds (rangeRow.removeFromLeft (boxW));
}

void LineageAudioProcessorEditor::CalibratedMeterPanel::drawVerticalTpBar (juce::Graphics& g,
                                                                           juce::Rectangle<float> bounds,
                                                                           float currentDb,
                                                                           float holdDb,
                                                                           const juce::String& tag,
                                                                           bool isLoudnessBar)
{
    constexpr float minDb = -36.0f;
    constexpr float maxDb = 0.0f;

    g.setColour (LineagePalette::screenBlack);
    g.fillRoundedRectangle (bounds, 3.0f);
    g.setColour (LineagePalette::borderDark);
    g.drawRoundedRectangle (bounds, 3.0f, 1.0f);

    const float norm  = juce::jlimit (0.0f, 1.0f, (currentDb - minDb) / (maxDb - minDb));
    const float fillH = norm * bounds.getHeight();
    auto fillRect     = bounds.withTop (bounds.getBottom() - fillH).reduced (1.5f, 1.0f);

    if (fillH > 1.0f)
    {
        // Proper mastering calibration:
        // -36 to -3 dBTP = clean emerald/green
        // -3 to -0.3 dBTP = warm amber warning
        // > -0.3 dBTP = red clip/ceiling zone (so -4 dBTP stays cleanly green!)
        juce::ColourGradient grad (LineagePalette::meterRed,   bounds.getX(), bounds.getY(),
                                   LineagePalette::meterGreen, bounds.getX(), bounds.getBottom(), false);
        grad.addColour (0.015, LineagePalette::warmAmber);  // ~ -0.5 dBTP
        grad.addColour (0.09,  LineagePalette::meterGreen); // ~ -3.2 dBTP and below = pure green

        if (isLoudnessBar)
        {
            const bool inTarget = (currentDb >= targetMinLufs && currentDb <= targetMaxLufs);
            g.setColour (inTarget ? LineagePalette::warmYellow : LineagePalette::sustainEmerald);
        }
        else
        {
            g.setFillType (grad);
        }

        g.fillRect (fillRect);
    }

    // Peak hold tick
    if (holdDb > minDb)
    {
        const float holdNorm = juce::jlimit (0.0f, 1.0f, (holdDb - minDb) / (maxDb - minDb));
        const float holdY    = bounds.getBottom() - holdNorm * bounds.getHeight();
        g.setColour (holdDb > -0.05f ? LineagePalette::meterRed : LineagePalette::silverBright);
        g.fillRect (bounds.getX() + 1.0f, holdY - 1.0f, bounds.getWidth() - 2.0f, 2.0f);
    }

    g.setFont (LineageLookAndFeel::getInterFont (10.0f, true));
    g.setColour (LineagePalette::silverText);
    g.drawText (tag,
                static_cast<int> (bounds.getX() - 4),
                static_cast<int> (bounds.getBottom() + 4),
                static_cast<int> (bounds.getWidth() + 8),
                14,
                juce::Justification::centred, false);
}

void LineageAudioProcessorEditor::CalibratedMeterPanel::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().reduced (12, 10).toFloat();

    g.setFont (LineageLookAndFeel::getInterFont (11.0f, true));
    g.setColour (LineagePalette::silverText);
    g.drawText ("METERING", area.removeFromTop (16.0f).toNearestInt(),
                juce::Justification::centredLeft, false);

    area.removeFromTop (6.0f);
    area.removeFromBottom (52.0f); // Footer Target Min/Max controls

    auto readoutArea = area.removeFromBottom (46.0f);
    area.removeFromBottom (6.0f);

    const float barW   = 22.0f;
    const float gap    = 14.0f;
    const float totalW = barW * 3.0f + gap * 2.0f + 26.0f;
    const float startX = area.getCentreX() - totalW * 0.5f + 24.0f;

    auto meterHeightArea = area.withTrimmedBottom (18.0f);

    g.setFont (LineageLookAndFeel::getInterFont (9.5f, false));
    for (int db = 0; db >= -36; db -= 6)
    {
        const float norm = (static_cast<float> (db) + 36.0f) / 36.0f;
        const float y    = meterHeightArea.getBottom() - norm * meterHeightArea.getHeight();
        g.setColour (LineagePalette::silverMuted.withAlpha (0.75f));
        g.drawText (juce::String (db),
                    static_cast<int> (startX - 28.0f),
                    static_cast<int> (y - 6.0f),
                    24, 12,
                    juce::Justification::centredRight, false);
    }

    auto inBar   = juce::Rectangle<float> (startX, meterHeightArea.getY(), barW, meterHeightArea.getHeight());
    auto outBar  = inBar.translated (barW + gap, 0.0f);
    auto lufsBar = outBar.translated (barW + gap, 0.0f);

    drawVerticalTpBar (g, inBar,   inTp,  inHold,  "IN",     false);
    drawVerticalTpBar (g, outBar,  outTp, outHold, "OUT",    false);
    drawVerticalTpBar (g, lufsBar, shortTermLufs, shortTermLufs, "LUFS-S", true);

    // User-definable Min/Max target zone bracket over LUFS-S bar
    const float minNorm = juce::jlimit (0.0f, 1.0f, (targetMinLufs + 36.0f) / 36.0f);
    const float maxNorm = juce::jlimit (0.0f, 1.0f, (targetMaxLufs + 36.0f) / 36.0f);
    const float yTop    = lufsBar.getBottom() - maxNorm * lufsBar.getHeight();
    const float yBot    = lufsBar.getBottom() - minNorm * lufsBar.getHeight();

    auto targetZone = juce::Rectangle<float> (lufsBar.getX() - 3.0f, yTop,
                                              lufsBar.getWidth() + 6.0f,
                                              std::max (3.0f, yBot - yTop));
    g.setColour (LineagePalette::warmYellow.withAlpha (0.16f));
    g.fillRect (targetZone);
    g.setColour (LineagePalette::warmYellow.withAlpha (0.85f));
    g.drawRect (targetZone, 1.2f);

    // Numeric TP & LUFS readouts
    g.setFont (LineageLookAndFeel::getInterFont (11.0f, true));
    g.setColour (LineagePalette::silverBright);

    auto line1 = readoutArea.removeFromTop (15.0f);
    g.drawText ("OUT TP: " + (outHold > -90.0f ? juce::String (outHold, 2) + " dBTP" : "-inf"),
                line1.toNearestInt(), juce::Justification::centred, false);

    auto line2 = readoutArea.removeFromTop (15.0f);
    g.setColour (LineagePalette::silverText);
    g.drawText ("LUFS: " + (shortTermLufs > -90.0f ? juce::String (shortTermLufs, 1) : "-inf"),
                line2.toNearestInt(), juce::Justification::centred, false);

    auto line3 = readoutArea;
    g.setFont (LineageLookAndFeel::getInterFont (9.5f, true));
    g.setColour (LineagePalette::silverMuted);
    g.drawText ("TARGET MIN / MAX (LUFS)", line3.toNearestInt(), juce::Justification::centred, false);
}

//==============================================================================
// LineageAudioProcessorEditor
//==============================================================================
LineageAudioProcessorEditor::LineageAudioProcessorEditor (LineageAudioProcessor& p)
    : AudioProcessorEditor (&p),
      audioProcessor (p),
      faceplateImage (LineagePalette::loadOptionalBinaryImage ("Faceplate_png")),
      inputGainKnob        (p.apvts, "inputGain",        "INPUT GAIN",        "dB",   LineagePalette::tigerFlame, true),
      ceilingKnob          (p.apvts, "ceiling",          "CEILING",           "dBTP", LineagePalette::tigerFlame, true),
      transientSplitKnob   (p.apvts, "transientSplit",   "TRANSIENT SPLIT",   "%",    LineagePalette::amberEarth, false),
      transientReleaseKnob (p.apvts, "transientRelease", "TRANSIENT RELEASE", "ms",   LineagePalette::amberEarth, false),
      programReleaseKnob   (p.apvts, "programRelease",   "PROGRAM RELEASE",   "ms",   LineagePalette::amberEarth, false)
{
    setLookAndFeel (&lineageLnf);
    setResizable (false, false);
    setSize (840, 510);

    for (auto* btn : { &prevPresetBtn, &nextPresetBtn, &savePresetBtn, &delPresetBtn })
    {
        btn->setColour (juce::TextButton::textColourOffId, LineagePalette::silverBright);
        addAndMakeVisible (btn);
    }

    addAndMakeVisible (presetCombo);
    refreshPresetComboBox();

    presetCombo.onChange = [this]
    {
        const auto selected = presetCombo.getText();
        if (selected.isNotEmpty() && selected != audioProcessor.presetManager.getDisplayTitle())
            audioProcessor.presetManager.loadPresetByName (selected.trimCharactersAtEnd (" *"));
    };

    prevPresetBtn.onClick = [this] { audioProcessor.presetManager.loadPreviousPreset(); };
    nextPresetBtn.onClick = [this] { audioProcessor.presetManager.loadNextPreset(); };
    savePresetBtn.onClick = [this] { showSavePresetDialog(); };
    delPresetBtn.onClick  = [this]
    {
        audioProcessor.presetManager.deleteUserPreset (audioProcessor.presetManager.getCurrentPresetName());
        refreshPresetComboBox();
    };

    audioProcessor.presetManager.onPresetChanged = [this] { refreshPresetComboBox(); };

    addAndMakeVisible (transientSoloBtn);
    addAndMakeVisible (codecModeBtn);

    addAndMakeVisible (inputGainKnob);
    addAndMakeVisible (ceilingKnob);
    addAndMakeVisible (transientSplitKnob);
    addAndMakeVisible (transientReleaseKnob);
    addAndMakeVisible (programReleaseKnob);

    addAndMakeVisible (grTrace);
    addAndMakeVisible (meterPanel);

    transientSoloAttach = std::make_unique<ButtonAttachment> (audioProcessor.apvts, "transientSolo", transientSoloBtn);
    codecModeAttach     = std::make_unique<ButtonAttachment> (audioProcessor.apvts, "codecMode", codecModeBtn);

    auto* ditherButtons = new juce::TextButton* [4] { &ditherOffBtn, &dither24Btn, &dither16Btn, &dither16NsBtn };
    for (int i = 0; i < 4; ++i)
    {
        auto* btn = ditherButtons[i];
        btn->setClickingTogglesState (false);
        btn->setColour (juce::TextButton::textColourOffId, LineagePalette::silverMuted);
        btn->setColour (juce::TextButton::textColourOnId,  LineagePalette::silverBright);
        btn->onClick = [this, i]
        {
            if (ditherParamAttach != nullptr)
                ditherParamAttach->setValueAsCompleteGesture (static_cast<float> (i));
        };
        addAndMakeVisible (btn);
    }
    delete[] ditherButtons;

    if (auto* ditherParam = audioProcessor.apvts.getParameter ("ditherMode"))
    {
        ditherParamAttach = std::make_unique<juce::ParameterAttachment> (
            *ditherParam,
            [this] (float newVal) { updateDitherButtonStates (static_cast<int> (std::round (newVal))); },
            nullptr);
        ditherParamAttach->sendInitialUpdate();
    }

    grTrace.setBufferedToImage (true);
    meterPanel.setBufferedToImage (true);
    startTimerHz (30);
}

LineageAudioProcessorEditor::~LineageAudioProcessorEditor()
{
    stopTimer();
    audioProcessor.presetManager.onPresetChanged = nullptr;
    setLookAndFeel (nullptr);
}

void LineageAudioProcessorEditor::refreshPresetComboBox()
{
    presetCombo.clear (juce::dontSendNotification);
    const auto names = audioProcessor.presetManager.getAllPresetNames();
    int itemId = 1;
    for (const auto& name : names)
        presetCombo.addItem (name, itemId++);

    presetCombo.setText (audioProcessor.presetManager.getDisplayTitle(), juce::dontSendNotification);
}

void LineageAudioProcessorEditor::showSavePresetDialog()
{
    auto* dialog = new juce::AlertWindow ("Save Mastering Preset",
                                          "Enter a preset name:",
                                          juce::MessageBoxIconType::NoIcon);
    dialog->addTextEditor ("presetName", audioProcessor.presetManager.getCurrentPresetName(), "Preset Name");
    dialog->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    dialog->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    dialog->enterModalState (true, juce::ModalCallbackFunction::create ([this, dialog] (int result)
    {
        if (result == 1)
        {
            const auto name = dialog->getTextEditorContents ("presetName").trim();
            if (name.isNotEmpty())
            {
                audioProcessor.presetManager.saveUserPreset (name);
                refreshPresetComboBox();
            }
        }
        delete dialog;
    }));
}

void LineageAudioProcessorEditor::timerCallback()
{
    LineageAudioProcessor::GrTracePoint points[128];
    const int count = audioProcessor.pullGrHistory (points, 128);
    for (int i = 0; i < count; ++i)
        grTrace.pushSample (points[i].totalGrDb, points[i].sustainGrDb);

    if (count > 0)
        grTrace.repaint();

    meterPanel.updateReadings (audioProcessor.getInputTruePeakDb(),
                               audioProcessor.getOutputTruePeakDb(),
                               audioProcessor.getMomentaryLufs(),
                               audioProcessor.getShortTermLufs());
}

void LineageAudioProcessorEditor::drawLogo (juce::Graphics& g, juce::Rectangle<int> area)
{
    g.setFont (LineageLookAndFeel::getGaramondItalicFont (26.0f));

    auto textRect = area.toFloat();
    const float cx = textRect.getCentreX();
    const float cy = textRect.getCentreY();

    g.saveState();
    g.addTransform (juce::AffineTransform::translation (-cx, -cy)
                        .followedBy (juce::AffineTransform::shear (-0.10f, 0.0f))
                        .followedBy (juce::AffineTransform::translation (cx, cy)));

    g.setColour (LineagePalette::screenBlack.withAlpha (0.85f));
    g.drawText ("Lineage", textRect.translated (1.2f, 1.8f), juce::Justification::centredLeft);

    g.setColour (LineagePalette::silverBright);
    g.drawText ("Lineage", textRect, juce::Justification::centredLeft);
    g.restoreState();
}

void LineageAudioProcessorEditor::paint (juce::Graphics& g)
{
    // 1. Cat's-eye green #5F6440 fallback canvas (or Blender green-to-black faceplate when present)
    if (faceplateImage.isValid())
        g.drawImageWithin (faceplateImage, 0, 0, getWidth(), getHeight(), juce::RectanglePlacement::stretchToFit);
    else
        g.fillAll (LineagePalette::fallbackBgGreen);

    // Outer subtle silver pinstripe frame (matching Inverness chassis frame)
    g.setColour (LineagePalette::silverText.withAlpha (0.16f));
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (4.0f), 8.0f, 1.0f);

    // 2. Top Header Bar (#001F05 with black border)
    g.setColour (LineagePalette::cardEmeraldBlack);
    g.fillRect (headerBounds);
    g.setColour (LineagePalette::pureBlack);
    g.drawLine (0.0f, static_cast<float> (headerBounds.getBottom()),
                static_cast<float> (getWidth()), static_cast<float> (headerBounds.getBottom()), 1.5f);

    drawLogo (g, headerBounds.withTrimmedLeft (18));

    // 3. #001F05 Section Cards with Black Border Outlines
    auto drawSectionCard = [&g] (juce::Rectangle<int> bounds, const juce::String& sectionTitle)
    {
        const auto r = bounds.toFloat();
        g.setColour (LineagePalette::cardEmeraldBlack);
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (LineagePalette::pureBlack);
        g.drawRoundedRectangle (r, 8.0f, 1.5f);

        if (sectionTitle.isNotEmpty())
        {
            g.setFont (LineageLookAndFeel::getInterFont (11.0f, true));
            g.setColour (LineagePalette::silverText);
            g.drawText (sectionTitle,
                        bounds.reduced (14, 9).removeFromTop (16),
                        juce::Justification::centredLeft, false);
        }
    };

    drawSectionCard (mainStageCard,  "DRIVE & CEILING");
    drawSectionCard (ballisticsCard, "TRANSIENT SEPARATION & BALLISTICS");
    drawSectionCard (meterCard,      "");
    drawSectionCard (ditherCard,     "DITHER");
}

void LineageAudioProcessorEditor::resized()
{
    auto area = getLocalBounds();

    // Top Header Bar (46 px)
    headerBounds = area.removeFromTop (46);
    auto hdrRight = headerBounds.reduced (14, 10);

    delPresetBtn.setBounds  (hdrRight.removeFromRight (44));
    hdrRight.removeFromRight (4);
    savePresetBtn.setBounds (hdrRight.removeFromRight (52));
    hdrRight.removeFromRight (6);
    nextPresetBtn.setBounds (hdrRight.removeFromRight (26));
    hdrRight.removeFromRight (3);
    presetCombo.setBounds   (hdrRight.removeFromRight (210));
    hdrRight.removeFromRight (3);
    prevPresetBtn.setBounds (hdrRight.removeFromRight (26));
    hdrRight.removeFromRight (14);

    codecModeBtn.setBounds     (hdrRight.removeFromRight (136));
    hdrRight.removeFromRight (8);
    transientSoloBtn.setBounds (hdrRight.removeFromRight (130));

    // Main Workspace Padding
    auto content = area.reduced (14, 14);

    // Right Column: Calibrated Metering Card + Compact Dither Card (190 px wide)
    auto rightCol = content.removeFromRight (190);
    ditherCard    = rightCol.removeFromBottom (58);
    rightCol.removeFromBottom (10);
    meterCard     = rightCol;
    meterPanel.setBounds (meterCard);

    {
        auto dInner = ditherCard.reduced (10, 8).withTrimmedTop (18);
        const int gap = 4;
        const int btnW = (dInner.getWidth() - gap * 3) / 4;
        ditherOffBtn.setBounds  (dInner.removeFromLeft (btnW));
        dInner.removeFromLeft (gap);
        dither24Btn.setBounds   (dInner.removeFromLeft (btnW));
        dInner.removeFromLeft (gap);
        dither16Btn.setBounds   (dInner.removeFromLeft (btnW));
        dInner.removeFromLeft (gap);
        dither16NsBtn.setBounds (dInner);
    }

    content.removeFromRight (14);

    // Top-Left: Inverness Recessed Screen GR Trace Display (154 px tall)
    grTrace.setBounds (content.removeFromTop (154));
    content.removeFromTop (14);

    // Bottom Row Cards: Drive & Ceiling (left) + Transient Separation & Ballistics (right)
    mainStageCard  = content.removeFromLeft (250);
    content.removeFromLeft (14);
    ballisticsCard = content;

    // Layout Large Knobs inside Drive & Ceiling Card
    {
        auto inner = mainStageCard.reduced (12, 12).withTrimmedTop (22);
        const int colW = inner.getWidth() / 2;
        inputGainKnob.setBounds (inner.removeFromLeft (colW).reduced (4, 0));
        ceilingKnob.setBounds   (inner.reduced (4, 0));
    }

    // Layout Small Knobs inside Transient Separation & Ballistics Card
    {
        auto inner = ballisticsCard.reduced (12, 12).withTrimmedTop (22);
        const int colW = inner.getWidth() / 3;
        transientSplitKnob.setBounds   (inner.removeFromLeft (colW).reduced (4, 0));
        transientReleaseKnob.setBounds (inner.removeFromLeft (colW).reduced (4, 0));
        programReleaseKnob.setBounds   (inner.reduced (4, 0));
    }
}

void LineageAudioProcessorEditor::updateDitherButtonStates (int modeIndex)
{
    juce::TextButton* btns[4] = { &ditherOffBtn, &dither24Btn, &dither16Btn, &dither16NsBtn };
    for (int i = 0; i < 4; ++i)
    {
        const bool active = (i == modeIndex);
        btns[i]->setToggleState (active, juce::dontSendNotification);
        btns[i]->setColour (juce::TextButton::textColourOffId,
                            active ? LineagePalette::silverBright : LineagePalette::silverMuted);
        btns[i]->repaint();
    }
}