#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "PresetPage.h"

// The 6-lane step grid (same layout and mouse gestures as the Max for Live device).
class GridComponent : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit GridComponent (SeqPigProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    juce::String getTooltip() override;   // explains the lock row when hovering the step numbers
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    static constexpr float LW = 170.0f, HH = 14.0f;
    static constexpr float RX = 34.0f, RW = 13.0f;    // rotate-left / rotate-right buttons: x of the first, width of each
    static constexpr float AX = 63.0f, AW = 55.0f;    // randomness-amount box: x, width
    static constexpr float DX = 121.0f, DW = 22.0f;   // clock-divider box (x1, /2 ...)
    static constexpr float NX = 146.0f, NW = 21.0f;   // lane-length box   // label column width, lock-row height

private:
    SeqPigProcessor& proc;
    float rowH() const { return ((float) getHeight() - HH) / (float) seqpig::NL; }
    float cellW() const { return ((float) getWidth() - LW) / (float) seqpig::NSTEPS; }
    int valueAt (int lane, float y) const;

    enum class Drag { None, Paint, Amount, Div, LaneLen, Scale };
    void showLaneMenu (int lane, bool divider);
    Drag drag = Drag::None;
    int dragLane = 0, paintVal = 0, startVal = 0;
    float startY = 0, startX = 0;
    bool moved = false;
    std::array<int, seqpig::NSTEPS> orig {};
};

// Compact dropdowns: smaller text and a slim arrow so short values fit in narrow boxes.
struct CompactLook : public juce::LookAndFeel_V4
{
    static constexpr float textSize = 10.0f;   // matches the grid's lane labels
    juce::Font getComboBoxFont (juce::ComboBox&) override { return juce::FontOptions (textSize); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return juce::FontOptions (textSize); }
    juce::Font getPopupMenuFont() override { return juce::FontOptions (12.0f); }
    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool down) override
    {
        const float tick = textSize * 1.2f;
        drawTickBox (g, b, 3.0f, ((float) b.getHeight() - tick) * 0.5f, tick, tick,
                     b.getToggleState(), b.isEnabled(), highlighted, down);
        g.setColour (b.findColour (juce::ToggleButton::textColourId).withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.5f));
        g.setFont (juce::FontOptions (textSize));
        g.drawFittedText (b.getButtonText(), b.getLocalBounds().withTrimmedLeft (juce::roundToInt (tick) + 7).withTrimmedRight (2),
                          juce::Justification::centredLeft, 1);
    }
    juce::Label* createSliderTextBox (juce::Slider& s) override
    {
        auto* l = LookAndFeel_V4::createSliderTextBox (s);
        l->setFont (juce::FontOptions (textSize));
        return l;
    }
    void positionComboBoxText (juce::ComboBox& b, juce::Label& l) override
    {
        l.setBounds (1, 0, b.getWidth() - 10, b.getHeight());
        l.setFont (getComboBoxFont (b));
    }
    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& b) override
    {
        auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
        g.setColour (b.findColour (juce::ComboBox::backgroundColourId));
        g.fillRoundedRectangle (r, 2.5f);
        g.setColour (b.findColour (juce::ComboBox::outlineColourId));
        g.drawRoundedRectangle (r, 2.5f, 1.0f);
        juce::Path arrow;
        const float cx = (float) w - 5.5f, cy = (float) h * 0.5f;
        arrow.addTriangle (cx - 3.0f, cy - 1.5f, cx + 3.0f, cy - 1.5f, cx, cy + 2.0f);
        g.setColour (b.findColour (juce::ComboBox::arrowColourId).withAlpha (b.isEnabled() ? 0.9f : 0.3f));
        g.fillPath (arrow);
    }
};

class SeqPigEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit SeqPigEditor (SeqPigProcessor&);
    ~SeqPigEditor() override { setLookAndFeel (nullptr); }
    void paint (juce::Graphics&) override;
    void resized() override;

    // Height of one step row (before the 1.5x scale). 48 = option E (the original was 24.33).
    inline static float stepRowH = 48.0f;

private:
    void timerCallback() override;
    SeqPigProcessor& proc;
    CompactLook look;
    static constexpr int baseW = 800;
    const int gridH = juce::roundToInt (GridComponent::HH + seqpig::NL * stepRowH);
    const int baseH = gridH + 9;
    static constexpr float uiScale = 1.5f;
    juce::Component content;   // holds both pages; scaled by uiScale
    juce::Component seqPage;   // grid + sequencer controls + preset browser
    GridComponent grid;
    PresetManager presetManager { proc };
    PresetPage presetPage { proc, presetManager };   // page 2

    juce::TooltipWindow tooltips { this, 600 };

    using APVTS = juce::AudioProcessorValueTreeState;
    juce::ComboBox mode, arp, play, rate, dir, scale, autoRegen;
    juce::Slider len, swing, velBlend, reset, transpose;
    juce::ToggleButton snap { "Snap" };
    juce::TextButton regenB { "Regen" }, undoB { "Undo" }, redoB { "Redo" }, clearB { "Clear" };
    juce::Label lPlay, lRate, lDir, lLen, lSwing, lVel, lReset, lTrsp, lScale, lAuto;
    std::vector<std::unique_ptr<APVTS::ComboBoxAttachment>> comboAtt;
    std::vector<std::unique_ptr<APVTS::SliderAttachment>> sliderAtt;
    std::unique_ptr<APVTS::ButtonAttachment> snapAtt;
    int lastVersion = -1;

    void setupCombo (juce::ComboBox&, const char* paramId, const juce::String& tip);
    void setupNumber (juce::Slider&, const char* paramId, const juce::String& tip);
    void setupLabel (juce::Label&, const juce::String& text);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SeqPigEditor)
};
