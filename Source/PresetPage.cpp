#include "PresetPage.h"
#include "PluginProcessor.h"

namespace
{
    const juce::Colour bg (0xff303030), listBg (0xff262626), rowSel (0xff4a4a58), text (0xffe0e0e0),
                       dim (0xff9a9a9a), star (0xffffc83c), starOff (0xff5a5a5a);

    void drawStar (juce::Graphics& g, juce::Rectangle<float> r, bool on)
    {
        juce::Path p;
        p.addStar (r.getCentre(), 5, r.getWidth() * 0.22f, r.getWidth() * 0.48f);
        g.setColour (on ? star : starOff);
        if (on) g.fillPath (p); else g.strokePath (p, juce::PathStrokeType (1.0f));
    }
}

// ============================================================== tag cloud
void TagCloud::setTags (const juce::StringArray& all, const juce::StringArray& selected)
{
    chips.clear();
    for (auto& t : all)
    {
        auto* b = chips.add (new juce::TextButton (t));
        b->setClickingTogglesState (true);
        b->setToggleState (selected.contains (t), juce::dontSendNotification);
        b->setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3a3a40));
        b->setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffc8962a));
        b->setColour (juce::TextButton::textColourOnId, juce::Colours::black);
        b->setTooltip ("Show only presets tagged \"" + t + "\". Turn on several tags to narrow it down further.");
        b->onClick = [this] { if (onChange) onChange(); };
        addAndMakeVisible (b);
    }
}

juce::StringArray TagCloud::getSelected() const
{
    juce::StringArray s;
    for (auto* b : chips) if (b->getToggleState()) s.add (b->getButtonText());
    return s;
}

void TagCloud::layoutFor (int width)
{
    const juce::Font f (juce::FontOptions (10.0f));
    int x = 0, y = 0;
    const int h = 15, gap = 3;
    for (auto* b : chips)
    {
        const int w = juce::jmin (width, juce::roundToInt (juce::GlyphArrangement::getStringWidth (f, b->getButtonText())) + 14);
        if (x > 0 && x + w > width) { x = 0; y += h + gap; }
        b->setBounds (x, y, w, h);
        x += w + gap;
    }
    setSize (width, chips.isEmpty() ? 0 : y + h);
}

// ============================================================== preset page
PresetPage::PresetPage (SeqPigProcessor& p, PresetManager& pm) : proc (p), presets (pm)
{
    auto setupEditor = [this] (juce::TextEditor& e, const juce::String& hint, const juce::String& tip)
    {
        e.setFont (juce::FontOptions (10.5f));
        e.setTextToShowWhenEmpty (hint, dim);
        e.setColour (juce::TextEditor::backgroundColourId, listBg);
        e.setColour (juce::TextEditor::outlineColourId, juce::Colour (0xff484848));
        e.setIndents (4, 1);
        e.setTooltip (tip);
        addAndMakeVisible (e);
    };
    auto setupLabel = [this] (juce::Label& l, const juce::String& t)
    {
        l.setText (t, juce::dontSendNotification);
        l.setFont (juce::FontOptions (10.0f));
        l.setColour (juce::Label::textColourId, juce::Colour (0xffb3b3b3));
        addAndMakeVisible (l);
    };

    setupEditor (search, "Search names and tags", "Type to show only presets whose name or tags contain this text.");
    search.onTextChange = [this] { applyFilter(); };
    setupEditor (nameEd, "Preset name", "Name used when you press Save. Saving with an existing name replaces that preset.");
    setupEditor (tagsEd, "bass, dark, ...", "Tags for this preset, separated by commas. Used by Save and Set Tags.");
    nameEd.onReturnKey = [this] { doSave(); };

    favOnly.setTooltip ("Show only your favourite presets.");
    favOnly.onClick = [this] { applyFilter(); };
    addAndMakeVisible (favOnly);

    list.setRowHeight (16);
    list.setColour (juce::ListBox::backgroundColourId, listBg);
    list.setColour (juce::ListBox::outlineColourId, juce::Colour (0xff484848));
    list.setOutlineThickness (1);
    list.setTooltip ("Click a preset to select it, double-click to load it. Click the star to make it a favourite.");
    addAndMakeVisible (list);

    emptyMsg.setFont (juce::FontOptions (10.5f));
    emptyMsg.setColour (juce::Label::textColourId, dim);
    emptyMsg.setJustificationType (juce::Justification::centred);
    emptyMsg.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (emptyMsg);

    setupLabel (tagTitle, "Filter by tag");
    tagView.setViewedComponent (&tagCloud, false);
    tagView.setScrollBarsShown (true, false);
    tagView.setScrollBarThickness (6);
    addAndMakeVisible (tagView);
    tagCloud.onChange = [this] { applyFilter(); };

    setupLabel (lName, "Name");
    setupLabel (lTags, "Tags");
    statusLbl.setFont (juce::FontOptions (10.0f));
    statusLbl.setColour (juce::Label::textColourId, dim);
    statusLbl.setJustificationType (juce::Justification::topLeft);
    statusLbl.setMinimumHorizontalScale (1.0f);
    addAndMakeVisible (statusLbl);

    favB.setClickingTogglesState (true);
    favB.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffc8962a));
    favB.setColour (juce::TextButton::textColourOnId, juce::Colours::black);

    saveB.setTooltip ("Save the current pattern and settings under the name above, with the tags above.");
    loadB.setTooltip ("Load the selected preset (replaces the current pattern and settings).");
    deleteB.setTooltip ("Move the selected preset to the Trash / Recycle Bin (click twice).");
    favB.setTooltip ("Favourite on/off for the selected preset (or for the next Save if none is selected).");
    setTagsB.setTooltip ("Give the selected preset the tags typed above, without changing its pattern.");
    prevB.setTooltip ("Load the previous preset in the list.");
    nextB.setTooltip ("Load the next preset in the list.");

    saveB.onClick   = [this] { doSave(); };
    loadB.onClick   = [this] { loadRow (list.getSelectedRow()); };
    deleteB.onClick = [this] { doDelete(); };
    favB.onClick    = [this]
    {
        if (auto* p = selectedPreset())
        {
            const auto name = p->name;
            presets.setFavorite (*p, favB.getToggleState());
            refresh();
            selectByName (name);
        }
    };
    setTagsB.onClick = [this]
    {
        if (auto* p = selectedPreset())
        {
            const auto name = p->name;
            presets.setTags (*p, PresetManager::parseTags (tagsEd.getText()));
            refresh();
            selectByName (name);
            status ("Tags updated for \"" + name + "\".");
        }
        else status ("Select a preset first.");
    };
    prevB.onClick = [this] { if (! shown.empty()) loadRow (juce::jmax (0, list.getSelectedRow() - 1)); };
    nextB.onClick = [this] { if (! shown.empty()) loadRow (juce::jmin ((int) shown.size() - 1, list.getSelectedRow() + 1)); };

    for (auto* b : { &saveB, &loadB, &deleteB, &favB, &setTagsB, &prevB, &nextB }) addAndMakeVisible (b);

    nameEd.setText (proc.getPresetName(), false);
    refresh();
    selectByName (proc.getPresetName());
    status ("Presets folder:\n" + PresetManager::folder().getFullPathName());
}

void PresetPage::paint (juce::Graphics& g)
{
    g.fillAll (bg);
    g.setColour (juce::Colour (0xff1c1c1c));          // divider from the sequencer above
    g.fillRect (0, 0, getWidth(), 2);
}

void PresetPage::resized()
{
    const int listH = getHeight() - 30;
    search.setBounds (4, 6, 330, 16);
    favOnly.setBounds (338, 6, 66, 16);
    list.setBounds (4, 26, 400, listH);
    emptyMsg.setBounds (list.getBounds().reduced (8));

    tagTitle.setBounds (408, 6, 196, 16);
    tagView.setBounds (410, 26, 196, listH);
    tagCloud.layoutFor (tagView.getWidth() - 8);

    const int A = 612, B = 688, LW = 29;
    lName.setBounds (A, 6, LW, 16);   nameEd.setBounds (A + LW, 6, 150 - LW, 16);
    lTags.setBounds (A, 24, LW, 16);  tagsEd.setBounds (A + LW, 24, 150 - LW, 16);
    saveB.setBounds (A, 44, 72, 18);      favB.setBounds (B, 44, 74, 18);
    loadB.setBounds (A, 64, 72, 18);      deleteB.setBounds (B, 64, 74, 18);
    setTagsB.setBounds (A, 84, 72, 18);   prevB.setBounds (B, 84, 36, 18);  nextB.setBounds (B + 38, 84, 36, 18);
    statusLbl.setBounds (A - 2, 104, 154, getHeight() - 106);
}

void PresetPage::refresh()
{
    const auto keepTags = tagCloud.getSelected();
    presets.rescan();
    const auto all = presets.allTags();
    juce::StringArray sel;
    for (auto& t : keepTags) if (all.contains (t)) sel.add (t);
    tagCloud.setTags (all, sel);
    tagCloud.layoutFor (juce::jmax (40, tagView.getWidth() - 8));
    applyFilter();
}

void PresetPage::applyFilter()
{
    const auto needle = search.getText().trim();
    const auto tags = tagCloud.getSelected();
    shown.clear();
    const auto& all = presets.all();
    for (size_t i = 0; i < all.size(); ++i)
    {
        const auto& p = all[i];
        if (favOnly.getToggleState() && ! p.favorite) continue;
        bool hasAll = true;
        for (auto& t : tags) if (! p.tags.contains (t)) { hasAll = false; break; }
        if (! hasAll) continue;
        if (needle.isNotEmpty() && ! p.name.containsIgnoreCase (needle)
                                && ! p.tags.joinIntoString (" ").containsIgnoreCase (needle)) continue;
        shown.push_back ((int) i);
    }
    list.updateContent();
    list.repaint();

    if (all.empty())         emptyMsg.setText ("No presets yet.\nType a name on the right and press Save.", juce::dontSendNotification);
    else if (shown.empty())  emptyMsg.setText ("No presets match the filter.", juce::dontSendNotification);
    else                     emptyMsg.setText ({}, juce::dontSendNotification);

    // keep the selection on the same preset if it is still visible
    const auto name = selectedName;
    list.deselectAllRows();
    selectByName (name);
}

const PresetInfo* PresetPage::selectedPreset() const
{
    const int row = list.getSelectedRow();
    if (row < 0 || row >= (int) shown.size()) return nullptr;
    return &presets.all()[(size_t) shown[(size_t) row]];
}

void PresetPage::selectByName (const juce::String& name)
{
    if (name.isEmpty()) return;
    for (size_t r = 0; r < shown.size(); ++r)
        if (presets.all()[(size_t) shown[r]].name.equalsIgnoreCase (name))
        {
            list.selectRow ((int) r);
            return;
        }
}

void PresetPage::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (row < 0 || row >= (int) shown.size()) return;
    const auto& p = presets.all()[(size_t) shown[(size_t) row]];
    if (selected) g.fillAll (rowSel);
    drawStar (g, { 3.0f, 2.0f, (float) h - 4.0f, (float) h - 4.0f }, p.favorite);

    const bool current = p.name.equalsIgnoreCase (proc.getPresetName());
    g.setFont (juce::FontOptions (10.5f, current ? juce::Font::bold : juce::Font::plain));
    g.setColour (text);
    const int tagsW = 150;
    g.drawText (p.name, 20, 0, w - 24 - tagsW, h, juce::Justification::centredLeft, true);
    g.setFont (juce::FontOptions (10.5f));
    g.setColour (dim);
    g.drawText (p.tags.joinIntoString (", "), w - tagsW - 4, 0, tagsW, h, juce::Justification::centredRight, true);
}

void PresetPage::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    if (row < 0 || row >= (int) shown.size() || e.x > 18) return;
    const auto p = presets.all()[(size_t) shown[(size_t) row]];   // copy: the list is rebuilt below
    presets.setFavorite (p, ! p.favorite);
    refresh();
    selectByName (p.name);
}

void PresetPage::listBoxItemDoubleClicked (int row, const juce::MouseEvent& e)
{
    if (e.x > 18) loadRow (row);
}

void PresetPage::selectedRowsChanged (int)
{
    disarm();
    if (auto* p = selectedPreset())
    {
        selectedName = p->name;
        nameEd.setText (p->name, false);
        tagsEd.setText (p->tags.joinIntoString (", "), false);
        favB.setToggleState (p->favorite, juce::dontSendNotification);
    }
}

void PresetPage::loadRow (int row)
{
    if (row < 0 || row >= (int) shown.size()) { status ("Select a preset first."); return; }
    const auto p = presets.all()[(size_t) shown[(size_t) row]];
    list.selectRow (row);
    if (presets.load (p))
    {
        status ("Loaded \"" + p.name + "\".");
        list.repaint();
        if (onPresetLoaded) onPresetLoaded();
    }
    else status ("Could not read \"" + p.name + "\".");
}

void PresetPage::doSave()
{
    const auto name = nameEd.getText().trim();
    if (name.isEmpty()) { status ("Type a name first."); nameEd.grabKeyboardFocus(); return; }
    deleteArmed = false;
    if (presets.indexOf (name) >= 0 && ! saveArmed)
    {
        saveArmed = true;
        saveB.setButtonText ("Replace?");
        status ("\"" + name + "\" already exists. Click Replace? to overwrite it.");
        startTimer (4000);
        return;
    }
    disarm();
    if (presets.save (name, PresetManager::parseTags (tagsEd.getText()), favB.getToggleState()))
    {
        selectedName = name;
        refresh();
        selectByName (name);
        status ("Saved \"" + name + "\".");
    }
    else status ("Could not save. Check the presets folder:\n" + PresetManager::folder().getFullPathName());
}

void PresetPage::doDelete()
{
    auto* p = selectedPreset();
    if (p == nullptr) { status ("Select a preset first."); return; }
    saveArmed = false;
    if (! deleteArmed)
    {
        deleteArmed = true;
        deleteB.setButtonText ("Sure?");
        status ("Click Sure? to move \"" + p->name + "\" to the Trash.");
        startTimer (4000);
        return;
    }
    const auto name = p->name;
    disarm();
    presets.remove (*p);
    selectedName = {};
    refresh();
    status ("Moved \"" + name + "\" to the Trash.");
}

void PresetPage::disarm()
{
    saveArmed = deleteArmed = false;
    saveB.setButtonText ("Save");
    deleteB.setButtonText ("Delete");
    stopTimer();
}

void PresetPage::timerCallback() { disarm(); }

void PresetPage::status (const juce::String& s) { statusLbl.setText (s, juce::dontSendNotification); }
