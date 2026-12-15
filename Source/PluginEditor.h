#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

// The 6-lane step grid (same layout and mouse gestures as the Max for Live device).
class GridComponent : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit GridComponent (SeqPigProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    SeqPigProcessor& proc;
    static constexpr float LW = 118.0f, HH = 14.0f;
    float rowH() const { return ((float) getHeight() - HH) / (float) seqpig::NL; }
    float cellW() const { return ((float) getWidth() - LW) / (float) seqpig::NSTEPS; }
    int valueAt (int lane, float y) const;

    enum class Drag { None, Paint, Amount, LaneLen, Scale };
    Drag drag = Drag::None;
    int dragLane = 0, paintVal = 0, startVal = 0;
    float startY = 0;
    bool moved = false;
    std::array<int, seqpig::NSTEPS> orig {};
};

class SeqPigEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit SeqPigEditor (SeqPigProcessor&);
    ~SeqPigEditor() override = default;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    SeqPigProcessor& proc;
    static constexpr int baseW = 768, baseH = 169;
    static constexpr float uiScale = 1.5f;
    juce::Component content;   // holds every control; scaled by uiScale
    GridComponent grid;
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
