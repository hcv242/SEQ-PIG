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
    void mouseMove (const juce::MouseEvent&) override;   // the hovered step shows its value
    void mouseExit (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;   // deletes a CC curve point
    static constexpr float LW = 150.0f, HH = 14.0f;   // label column = right panel width
    static constexpr float RX = 34.0f, RW = 13.0f;    // rotate-left / rotate-right buttons: x of the first, width of each
    static constexpr float AX = 63.0f, AW = 35.0f;    // randomness-amount box: x, width
    static constexpr float DX = 101.0f, DW = 22.0f;   // clock-divider box (x1, /2 ...)
    static constexpr float NX = 126.0f, NW = 21.0f;   // lane-length box

private:
    SeqPigProcessor& proc;
    // Display order of the tracks (the engine/state order stays On, Pitch, Oct, Vel, Prob, Gate).
    // The CC tracks follow, one row each (1 to 4 of them).
    static constexpr std::array<int, 6> ROW_LANE { seqpig::L_ON, seqpig::L_PITCH, seqpig::L_OCT,
                                                   seqpig::L_GATE, seqpig::L_VEL, seqpig::L_PROB };
    int ccShown = 1;                                    // CC tracks shown (the editor sets it, the window grows with it)
    int numRows() const { return 6 + ccShown; }
    bool shown (int lane) const { return ! seqpig::isCC (lane) || lane - seqpig::L_CC < ccShown; }
    static int laneAtRow (int row) { return row < 6 ? ROW_LANE[(size_t) row] : seqpig::L_CC + row - 6; }
    static int rowOf (int lane) { if (seqpig::isCC (lane)) return 6 + lane - seqpig::L_CC;
                                  for (int r = 0; r < 6; ++r) if (ROW_LANE[(size_t) r] == lane) return r; return lane; }
    int laneAtY (float y) const { return laneAtRow (juce::jlimit (0, numRows() - 1, (int) ((y - HH) / rowH()))); }
    // top of the label-column boxes in a row: 22 high, sitting a little below centre to leave room for a caption
    static float boxTop (float rowY, float rh) { return rowY + rh / 2 - 10; }
    float rowH() const { return ((float) getHeight() - HH) / (float) numRows(); }
    int COLS = 16;                                      // steps shown: 32 (half as wide) when a track plays more than 16
    void updateCols (const seqpig::Pattern&);
    bool narrow() const { return COLS > 16; }
    template <typename F> void forLanes (int l, F f) { if (! editAll) { f (l); return; } for (int k = 0; k < seqpig::NL; ++k) if (shown (k)) f (k); }
    int hoverLane = -1, hoverStep = -1;                 // step under the mouse (its value is shown)
    int lastPaintStep = -1;                             // step being drawn while dragging
    int stepAtX (float x) const { return juce::jlimit (0, COLS - 1, (int) ((x - LW) / cellW())); }
    float cellW() const { return ((float) getWidth() - LW) / (float) COLS; }
    int valueAt (int lane, float y) const;

    enum class Drag { None, Paint, Amount, Div, LaneLen, Scale, CCNum, MsegPoint, MsegCurve , LaneEnd };
    int msegIdx = -1, hoverPoint = -1; float startCurve = 0;
    float curveX (double x, int n) const;
    float curveY (double v, float rowY, float rh) const;
    void drawCurve (juce::Graphics&, const seqpig::Pattern&, int lane, float y, float rh, float cw, int n) const;
    int curvePointAt (int lane, float x, float y) const;                              // locks the pattern
    int curvePointIn (const seqpig::Pattern&, int lane, float x, float y) const;      // caller holds the lock
    float curvePos (const seqpig::Pattern&, int lane, float x) const;                 // mouse x -> 0..1 along the curve
    float curveVal (int lane, float y) const;                                          // mouse y -> 0..127
    int ccIndex (int cc) const;          // 0 = Off, 1.. = CC 0..127
    void setCCIndex (int cc, int index);
    void showCCMenu (int cc);
    void showShapeMenu (int cc, juce::Point<float> at);   // ready-made curves, Invert, Reverse, add/remove track
    void showStepMenu (int lane, juce::Point<float> at);  // ready-made step patterns (+ Transpose on PITCH)
    void showStepActions (int step, juce::Point<float> at);   // right-click a step number: copy, cut, paste...
    seqpig::Pattern::StepValues stepClip {};
    bool stepClipValid = false;
public:
    void applyShape (int cc, int menuId);               // what the curve menu does (public for tests)
    void applyStepMenu (int lane, int menuId);          // what a track's right-click menu does (public for tests)
    int columns();                                      // 16 or 32 steps shown, for the current pattern
    bool editAll = false;                               // EDIT ALL: a track's CHANCE, DIV, LENGTH, ROTATE, dice and reset change every track
    static juce::Rectangle<float> editAllBox() { return { 28.0f, 1.0f, 52.0f, HH - 2.0f }; }
    float endMarkerX (const seqpig::Pattern&, int lane) const;   // where the track's end marker is drawn (or -100 if off screen)
    void setLaneLength (int lane, int len);             // end-marker drag: the track's LENGTH (raises Len if needed)
    void applyStepAction (int step, int menuId);        // what the step-number menu does (public for tests)
    bool hasStepClip() const { return stepClipValid; }
private:
    void addCCTrack();
    void removeCCTrack (int cc);
    juce::Rectangle<float> plusBox (int lane) const;     // "+" (last CC track) and "-" (any CC track when there are 2+)
    juce::Rectangle<float> minusBox (int lane) const;
public:
    std::function<void()> onCCTracksChanged;             // the editor resizes the window
    void setCCShown (int n) { ccShown = juce::jlimit (1, seqpig::NCC, n); hoverLane = hoverStep = hoverPoint = -1; repaint(); }
private:
    void showLaneMenu (int lane, bool divider);
    Drag drag = Drag::None;
    int dragLane = 0, paintVal = 0, startVal = 0;
    float startY = 0, startX = 0;
    bool moved = false;
    std::array<int, seqpig::NSTEPS> orig {};
};

// Compact dropdowns: smaller text and a slim arrow so short values fit in narrow boxes.
// One look for the whole plugin, matching the step grid: dark background, flat rounded boxes,
// bold light text, no outlines.
struct CompactLook : public juce::LookAndFeel_V4
{
    static constexpr float textSize = 10.0f;   // matches the grid's lane labels
    inline static const juce::Colour bg { 0xff1c1d21 }, box { 0xff33333d }, boxHover { 0xff3d3d49 }, boxDown { 0xff4a4a58 },
                                     text { 0xffe6e6ee }, label { 0xff9999a6 }, accent { 0xffc8962a }, listBg { 0xff2b2b33 };

    CompactLook()
    {
        using namespace juce;
        const Colour clear = Colours::transparentBlack;
        setColour (ResizableWindow::backgroundColourId, bg);
        setColour (ComboBox::backgroundColourId, box);          setColour (ComboBox::outlineColourId, clear);
        setColour (ComboBox::textColourId, text);               setColour (ComboBox::arrowColourId, label);
        setColour (ComboBox::focusedOutlineColourId, clear);
        setColour (TextButton::buttonColourId, box);            setColour (TextButton::buttonOnColourId, accent);
        setColour (TextButton::textColourOffId, text);          setColour (TextButton::textColourOnId, Colours::black);
        setColour (Label::textColourId, label);
        setColour (Slider::textBoxTextColourId, text);          setColour (Slider::textBoxBackgroundColourId, clear);
        setColour (Slider::textBoxOutlineColourId, clear);      setColour (Slider::backgroundColourId, box);
        setColour (Slider::trackColourId, clear);
        setColour (TextEditor::backgroundColourId, box);        setColour (TextEditor::outlineColourId, clear);
        setColour (TextEditor::focusedOutlineColourId, label.withAlpha (0.6f));
        setColour (TextEditor::textColourId, text);             setColour (TextEditor::highlightColourId, boxDown);
        setColour (CaretComponent::caretColourId, text);
        setColour (ToggleButton::textColourId, text);           setColour (ToggleButton::tickColourId, text);
        setColour (ToggleButton::tickDisabledColourId, label);
        setColour (ListBox::backgroundColourId, listBg);        setColour (ListBox::outlineColourId, clear);
        setColour (PopupMenu::backgroundColourId, bg);          // same as the left panel
        setColour (PopupMenu::highlightedBackgroundColourId, boxDown);
        setColour (PopupMenu::textColourId, text);              setColour (PopupMenu::highlightedTextColourId, Colours::white);
        setColour (PopupMenu::headerTextColourId, label);
        setColour (ScrollBar::thumbColourId, Colour (0xff5a5a68));
        setColour (TooltipWindow::backgroundColourId, Colour (0xff26272c));
        setColour (TooltipWindow::textColourId, text);          setColour (TooltipWindow::outlineColourId, box);
    }

    juce::Font getComboBoxFont (juce::ComboBox&) override { return juce::FontOptions (textSize, juce::Font::bold); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return juce::FontOptions (textSize, juce::Font::bold); }
    juce::Font getPopupMenuFont() override { return juce::FontOptions (9.5f); }   // menus are scaled with the plugin (1.5x)

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool hover, bool down) override
    {
        auto c = b.getToggleState() ? b.findColour (juce::TextButton::buttonOnColourId) : box;
        if (down) c = b.getToggleState() ? c.darker (0.2f) : boxDown;
        else if (hover) c = b.getToggleState() ? c.brighter (0.1f) : boxHover;
        g.setColour (c);
        g.fillRoundedRectangle (b.getLocalBounds().toFloat(), 2.5f);
    }
    void drawTickBox (juce::Graphics& g, juce::Component& c, float x, float y, float w, float h,
                      bool ticked, bool enabled, bool hover, bool) override
    {
        juce::Rectangle<float> r (x, y, w, h);
        g.setColour (hover ? boxHover : box);
        g.fillRoundedRectangle (r, 2.5f);
        if (ticked)
        {
            juce::Path tick;
            tick.startNewSubPath (r.getX() + w * 0.25f, r.getCentreY());
            tick.lineTo (r.getX() + w * 0.43f, r.getY() + h * 0.7f);
            tick.lineTo (r.getRight() - w * 0.22f, r.getY() + h * 0.3f);
            g.setColour (c.findColour (enabled ? juce::ToggleButton::tickColourId : juce::ToggleButton::tickDisabledColourId));
            g.strokePath (tick, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }
    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool down) override
    {
        const float tick = juce::jmin ((float) b.getHeight() - 2.0f, textSize * 1.4f);
        drawTickBox (g, b, 1.0f, ((float) b.getHeight() - tick) * 0.5f, tick, tick,
                     b.getToggleState(), b.isEnabled(), highlighted, down);
        g.setColour (b.findColour (juce::ToggleButton::textColourId).withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.5f));
        g.setFont (juce::FontOptions (textSize, juce::Font::bold));
        g.drawFittedText (b.getButtonText(), b.getLocalBounds().withTrimmedLeft (juce::roundToInt (tick) + 5).withTrimmedRight (1),
                          juce::Justification::centredLeft, 1);
    }
    juce::Label* createSliderTextBox (juce::Slider& s) override
    {
        auto* l = LookAndFeel_V4::createSliderTextBox (s);
        l->setFont (juce::FontOptions (textSize, juce::Font::bold));
        l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
        l->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
        return l;
    }
    // number box: flat rounded box (the value text is drawn by the text box on top)
    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float, float, float,
                           juce::Slider::SliderStyle, juce::Slider& s) override
    {
        g.setColour (s.isMouseOverOrDragging() ? boxHover : box);
        g.fillRoundedRectangle (juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h), 2.5f);
    }
    void positionComboBoxText (juce::ComboBox& b, juce::Label& l) override
    {
        l.setBounds (2, 0, b.getWidth() - 11, b.getHeight());
        l.setFont (getComboBoxFont (b));
    }
    void drawComboBox (juce::Graphics& g, int w, int h, bool down, int, int, int, int, juce::ComboBox& b) override
    {
        auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h);
        g.setColour (down ? boxDown : b.isMouseOver (true) ? boxHover : box);
        g.fillRoundedRectangle (r, 2.5f);
        juce::Path arrow;
        const float cx = (float) w - 6.0f, cy = (float) h * 0.5f;
        arrow.addTriangle (cx - 3.0f, cy - 1.5f, cx + 3.0f, cy - 1.5f, cx, cy + 2.0f);
        g.setColour (b.findColour (juce::ComboBox::arrowColourId).withAlpha (b.isEnabled() ? 0.9f : 0.3f));
        g.fillPath (arrow);
    }
};

// Drag this button onto a DAW track to drop the loop there as a MIDI clip.
struct MidiDragButton : public juce::TextButton
{
    MidiDragButton() : juce::TextButton ("Drag") {}
    std::function<juce::File()> makeFile;     // writes the .mid to drag
    void mouseDrag (const juce::MouseEvent& e) override
    {
        juce::TextButton::mouseDrag (e);
        if (dragging || e.getDistanceFromDragStart() < 5 || ! makeFile) return;
        const auto f = makeFile();
        if (! f.existsAsFile()) return;
        dragging = true;
        juce::Component::SafePointer<MidiDragButton> safe (this);
        juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this,
                                                                    [safe] { if (safe != nullptr) safe->dragging = false; });
    }
    void mouseUp (const juce::MouseEvent& e) override { juce::TextButton::mouseUp (e); dragging = false; }
    bool dragging = false;
};

class SeqPigEditor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit SeqPigEditor (SeqPigProcessor&);
    ~SeqPigEditor() override { setLookAndFeel (nullptr); }
    void paint (juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag (const juce::StringArray& files) override;   // drop a .mid on the plugin to load it
    void filesDropped (const juce::StringArray& files, int, int) override;

    // Height of one step row (before the 1.5x scale). 48 = option E (the original was 24.33).
    inline static float stepRowH = 48.0f;

private:
    void timerCallback() override;
    SeqPigProcessor& proc;
    CompactLook look;
    static constexpr int baseW = 800;
    int gridH = 0, baseH = 0;           // grow with the number of CC tracks
    int ccLayout = 0;
    int lastLen = -1;                   // to redraw the grid when Len changes the zoom
    void relayout();                    // sizes the grid and the window for the CC tracks shown
    static constexpr float uiScale = 1.5f;
    juce::Component content;   // holds both pages; scaled by uiScale
    juce::Component seqPage;   // grid + sequencer controls + preset browser
    GridComponent grid;
    PresetManager presetManager { proc };
    PresetPage presetPage { proc, presetManager };   // page 2

    std::unique_ptr<juce::TooltipWindow> tooltips;   // null = hints off
    juce::Label midiLbl;
    juce::TextButton loadMidiB { "Load" }, exportMidiB { "Export" };
    MidiDragButton dragMidiB;
    std::unique_ptr<juce::FileChooser> chooser;
    void loadMidi (const juce::File&);
    void midiStatus (const juce::String& text);
    juce::ToggleButton hintsB { "Hints" };
    static bool loadHintsSetting();
    static void saveHintsSetting (bool on);
    void applyHints();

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
