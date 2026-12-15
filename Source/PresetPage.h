#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "PresetManager.h"

// Clickable tag chips (several can be on; a preset must have all of them to show).
class TagCloud : public juce::Component
{
public:
    std::function<void()> onChange;
    void setTags (const juce::StringArray& all, const juce::StringArray& selected);
    juce::StringArray getSelected() const;
    void layoutFor (int width);   // sets its own height to fit
private:
    juce::OwnedArray<juce::TextButton> chips;
};

// Second page of the editor: browse, save, tag and favourite presets.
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
    void timerCallback() override;

    void applyFilter();
    const PresetInfo* selectedPreset() const;
    void selectByName (const juce::String&);
    void loadRow (int row);
    void doSave();
    void doDelete();
    void status (const juce::String&);
    void disarm();

    SeqPigProcessor& proc;
    PresetManager& presets;
    std::vector<int> shown;               // indices into presets.all() after filtering
    juce::String selectedName;

    juce::TextEditor search, nameEd, tagsEd;
    juce::ToggleButton favOnly { "Favs only" };
    juce::ListBox list { "Presets", this };
    juce::Label emptyMsg, tagTitle, lName, lTags, statusLbl;
    juce::Viewport tagView;
    TagCloud tagCloud;
    juce::TextButton saveB { "Save" }, loadB { "Load" }, deleteB { "Delete" }, favB { "Fav" },
                     setTagsB { "Set Tags" }, prevB { "Prev" }, nextB { "Next" };
    bool saveArmed = false, deleteArmed = false;
};
