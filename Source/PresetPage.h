#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "PresetManager.h"

// Compact preset browser that lives in the free space under the sequencer controls (150 x 155).
//   search + Favs | tag filter + < > | list (star = favourite, double-click = load, right-click = menu)
//   Name + Save | Tags + Tag
class PresetPage : public juce::Component,
                   private juce::ListBoxModel,
                   private juce::Timer
{
public:
    PresetPage (SeqPigProcessor&, PresetManager&);
    void refresh();                       // rescan the folder and redraw
    void resized() override;
    void paint (juce::Graphics&) override;
    std::function<void()> onPresetLoaded; // lets the editor redraw the grid

private:
    // ListBoxModel
    int getNumRows() override { return (int) shown.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
    void selectedRowsChanged (int row) override;
    juce::String getTooltipForRow (int row) override;
    void timerCallback() override;

    void applyFilter();
    const PresetInfo* selectedPreset() const;
    void selectByName (const juce::String&, bool scrollToIt = true);
    void loadRow (int row);
    void step (int delta);
    void doSave();
    void deletePreset (const PresetInfo&);
    void renamePreset (const PresetInfo&);
    std::unique_ptr<juce::AlertWindow> renameBox;
    void toggleFavourite (const PresetInfo&);
    void flash (juce::TextButton&, const juce::String& text);
    void disarm();

    SeqPigProcessor& proc;
    PresetManager& presets;
    std::vector<int> shown;               // indices into presets.all() after filtering
    juce::String selectedName;

    juce::TextEditor search, nameEd, tagsEd;
    juce::ToggleButton favOnly { "Favs" };
    juce::ComboBox tagFilter;
    juce::ListBox list { "Presets", this };
    juce::Label emptyMsg;
    juce::TextButton saveB { "Save" }, setTagsB { "Tag" }, prevB { "<" }, nextB { ">" };
    bool saveArmed = false;
};
