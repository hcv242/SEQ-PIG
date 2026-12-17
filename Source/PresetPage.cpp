#include "PresetPage.h"
#include "PluginProcessor.h"

namespace
{
    const juce::Colour rowSel (0xff4a4a58), text (0xffe6e6ee),
                       dim (0xff9999a6), star (0xffffc83c), starOff (0xff6a6a78);
    constexpr float fontSize = 10.0f;
    const char* allTags = "All tags";

    void drawStar (juce::Graphics& g, juce::Rectangle<float> r, bool on)
    {
        juce::Path p;
        p.addStar (r.getCentre(), 5, r.getWidth() * 0.22f, r.getWidth() * 0.48f);
        g.setColour (on ? star : starOff);
        if (on) g.fillPath (p); else g.strokePath (p, juce::PathStrokeType (1.0f));
    }
}

PresetPage::PresetPage (SeqPigProcessor& p, PresetManager& pm) : proc (p), presets (pm)
{
    auto setupEditor = [this] (juce::TextEditor& e, const juce::String& hint, const juce::String& tip)
    {
        e.setFont (juce::FontOptions (fontSize, juce::Font::bold));
        e.setTextToShowWhenEmpty (hint, dim);
        e.setIndents (3, 1);
        e.setTooltip (tip);
        addAndMakeVisible (e);
    };
    setupEditor (search, "Search presets", "Search: type part of a name or tag to show only matching presets. Clear the box to see all again.");
    search.onTextChange = [this] { applyFilter(); };
    setupEditor (nameEd, "Preset name", "Preset name used by Save (press Return to save). Selecting a preset in the list fills it in. Saving with a name that exists asks before replacing that preset.");
    setupEditor (tagsEd, "Tags: bass, dark", "Tags for this preset, separated by commas (e.g. bass, dark). Saved by Save; Tag applies them to the selected preset without changing its pattern.");
    nameEd.onReturnKey = [this] { doSave(); };

    favOnly.setTooltip ("Favs: show only presets with a yellow star. Click a preset's star in the list to make it a favourite.");
    favOnly.onClick = [this] { applyFilter(); };
    addAndMakeVisible (favOnly);

    tagFilter.setTooltip ("Tag filter: show only presets with this tag. All tags = no filter.");
    tagFilter.onChange = [this] { applyFilter(); };
    addAndMakeVisible (tagFilter);

    list.setRowHeight (14);
    addAndMakeVisible (list);

    emptyMsg.setFont (juce::FontOptions (fontSize));
    emptyMsg.setColour (juce::Label::textColourId, dim);
    emptyMsg.setJustificationType (juce::Justification::centred);
    emptyMsg.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (emptyMsg);

    saveB.setTooltip ("Save the current pattern and every setting as a preset, with the name and tags typed on the left. If the name exists, click again (Replace?) to overwrite it.");
    setTagsB.setTooltip ("Tag: give the selected preset the tags typed on the left, without changing its pattern or settings.");
    prevB.setTooltip ("Load the previous preset in the list (wraps around to the last one).");
    nextB.setTooltip ("Load the next preset in the list (wraps around to the first one).");
    saveB.onClick = [this] { doSave(); };
    setTagsB.onClick = [this]
    {
        if (auto* sel = selectedPreset())
        {
            const auto name = sel->name;
            presets.setTags (*sel, PresetManager::parseTags (tagsEd.getText()));
            refresh();
            selectByName (name);
            flash (setTagsB, "Done");
        }
        else flash (setTagsB, "Select");
    };
    prevB.onClick = [this] { step (-1); };
    nextB.onClick = [this] { step (+1); };
    for (auto* b : { &saveB, &setTagsB, &prevB, &nextB }) addAndMakeVisible (b);

    nameEd.setText (proc.getPresetName(), false);
    refresh();
    selectByName (proc.getPresetName());
}

void PresetPage::paint (juce::Graphics&) {}

void PresetPage::resized()
{
    const int W = getWidth(), H = getHeight(), pad = 2, bw = 44, fw = W - 2 * pad - bw - 2;
    search.setBounds (pad, pad, W - 2 * pad - 42, 15);
    favOnly.setBounds (W - pad - 40, pad, 40, 15);
    tagFilter.setBounds (pad, pad + 18, fw, 15);
    prevB.setBounds (pad + fw + 2, pad + 18, 21, 15);
    nextB.setBounds (W - pad - 21, pad + 18, 21, 15);
    const int listTop = pad + 36, bottom = H - pad;
    tagsEd.setBounds (pad, bottom - 15, fw, 15);     setTagsB.setBounds (pad + fw + 2, bottom - 15, bw, 15);
    nameEd.setBounds (pad, bottom - 33, fw, 15);     saveB.setBounds (pad + fw + 2, bottom - 33, bw, 15);
    list.setBounds (pad, listTop, W - 2 * pad, bottom - 36 - listTop);
    emptyMsg.setBounds (list.getBounds().reduced (4));
}

void PresetPage::refresh()
{
    const auto keepTag = tagFilter.getText();
    presets.rescan();
    tagFilter.clear (juce::dontSendNotification);
    tagFilter.addItem (allTags, 1);
    const auto tags = presets.allTags();
    for (int i = 0; i < tags.size(); ++i) tagFilter.addItem (tags[i], i + 2);
    const int keep = tags.indexOf (keepTag);
    tagFilter.setSelectedId (keep >= 0 ? keep + 2 : 1, juce::dontSendNotification);
    applyFilter();
}

void PresetPage::applyFilter()
{
    const auto needle = search.getText().trim();
    const auto tag = tagFilter.getSelectedId() > 1 ? tagFilter.getText() : juce::String();
    shown.clear();
    const auto& all = presets.all();
    for (size_t i = 0; i < all.size(); ++i)
    {
        const auto& p = all[i];
        if (favOnly.getToggleState() && ! p.favorite) continue;
        if (tag.isNotEmpty() && ! p.tags.contains (tag)) continue;
        if (needle.isNotEmpty() && ! p.name.containsIgnoreCase (needle)
                                && ! p.tags.joinIntoString (" ").containsIgnoreCase (needle)) continue;
        shown.push_back ((int) i);
    }
    list.updateContent();
    list.repaint();

    if (all.empty())         emptyMsg.setText ("No presets yet.\nType a name, press Save.", juce::dontSendNotification);
    else if (shown.empty())  emptyMsg.setText ("Nothing matches.", juce::dontSendNotification);
    else                     emptyMsg.setText ({}, juce::dontSendNotification);

    const auto name = selectedName;     // keep the selection on the same preset if it is still visible
    list.deselectAllRows();
    selectByName (name, false);
}

const PresetInfo* PresetPage::selectedPreset() const
{
    const int row = list.getSelectedRow();
    if (row < 0 || row >= (int) shown.size()) return nullptr;
    return &presets.all()[(size_t) shown[(size_t) row]];
}

void PresetPage::selectByName (const juce::String& name, bool scrollToIt)
{
    if (name.isEmpty()) return;
    for (size_t r = 0; r < shown.size(); ++r)
        if (presets.all()[(size_t) shown[r]].name.equalsIgnoreCase (name))
        {
            list.selectRow ((int) r, ! scrollToIt);
            return;
        }
}

void PresetPage::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (row < 0 || row >= (int) shown.size()) return;
    const auto& p = presets.all()[(size_t) shown[(size_t) row]];
    if (selected) g.fillAll (rowSel);
    drawStar (g, { 2.0f, 2.0f, (float) h - 4.0f, (float) h - 4.0f }, p.favorite);
    const bool current = p.name.equalsIgnoreCase (proc.getPresetName());
    g.setFont (juce::FontOptions (fontSize, juce::Font::bold));
    g.setColour (current ? juce::Colour (0xfff2d966) : text);
    g.drawText (p.name, 15, 0, w - 17, h, juce::Justification::centredLeft, true);
}

juce::String PresetPage::getTooltipForRow (int row)
{
    if (row < 0 || row >= (int) shown.size()) return {};
    const auto& p = presets.all()[(size_t) shown[(size_t) row]];
    return p.name + (p.tags.isEmpty() ? juce::String() : "  [" + p.tags.joinIntoString (", ") + "]")
         + "\nDouble-click to load it. Click the star to make it a favourite. Right-click for Load, Favourite, Rename, Show in Finder/Explorer and Delete (moves the file to the Trash).";
}

void PresetPage::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    if (row < 0 || row >= (int) shown.size()) return;
    const auto p = presets.all()[(size_t) shown[(size_t) row]];   // copy: the list may be rebuilt
    if (e.mods.isPopupMenu())
    {
        list.selectRow (row);
        juce::PopupMenu m;
        m.addItem (1, "Load");
        m.addItem (2, p.favorite ? "Remove from favourites" : "Add to favourites");
        m.addItem (4, "Rename...");
       #if JUCE_MAC
        m.addItem (5, "Show in Finder");
       #elif JUCE_WINDOWS
        m.addItem (5, "Show in Explorer");
       #else
        m.addItem (5, "Show in folder");
       #endif
        m.addSeparator();
        m.addItem (3, "Delete (move to Trash)");
        juce::Component::SafePointer<PresetPage> safe (this);
        m.setLookAndFeel (&getLookAndFeel());   // the plugin's colours and font, not JUCE\'s defaults
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&list).withMousePosition(),
                         [safe, p, row] (int r)
                         {
                             if (safe == nullptr) return;
                             if (r == 1) safe->loadRow (row);
                             if (r == 2) safe->toggleFavourite (p);
                             if (r == 3) safe->deletePreset (p);
                             if (r == 4) safe->renamePreset (p);
                             if (r == 5) p.file.revealToUser();   // opens the folder with the file selected
                         });
        return;
    }
    if (e.x <= 14) toggleFavourite (p);
}

void PresetPage::listBoxItemDoubleClicked (int row, const juce::MouseEvent& e)
{
    if (e.x > 14) loadRow (row);
}

void PresetPage::selectedRowsChanged (int)
{
    disarm();
    if (auto* p = selectedPreset())
    {
        selectedName = p->name;
        nameEd.setText (p->name, false);
        tagsEd.setText (p->tags.joinIntoString (", "), false);
    }
}

void PresetPage::toggleFavourite (const PresetInfo& p)
{
    // keep the list exactly where it is (no jump, no scroll)
    const auto name = p.name;
    const int scrollY = list.getViewport() != nullptr ? list.getViewport()->getViewPositionY() : 0;
    const auto selected = selectedName;
    presets.setFavorite (p, ! p.favorite);
    refresh();
    selectByName (selected.isNotEmpty() ? selected : name, false);
    if (auto* vp = list.getViewport()) vp->setViewPosition (0, scrollY);
}

void PresetPage::renamePreset (const PresetInfo& p)
{
    renameBox = std::make_unique<juce::AlertWindow> ("Rename preset", "New name for \"" + p.name + "\":", juce::MessageBoxIconType::NoIcon);
    renameBox->addTextEditor ("name", p.name);
    renameBox->addButton ("Rename", 1, juce::KeyPress (juce::KeyPress::returnKey));
    renameBox->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    if (auto* ed = renameBox->getTextEditor ("name")) ed->selectAll();
    juce::Component::SafePointer<PresetPage> safe (this);
    renameBox->enterModalState (true, juce::ModalCallbackFunction::create ([safe, p] (int r)
    {
        if (safe == nullptr || safe->renameBox == nullptr) return;
        const auto newName = safe->renameBox->getTextEditorContents ("name").trim();
        safe->renameBox.reset();
        if (r != 1) return;
        const auto why = safe->presets.rename (p, newName);
        if (why.isNotEmpty())
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Rename preset", why);
            return;
        }
        safe->refresh();
        safe->selectByName (newName, true);
    }), false);
}

void PresetPage::deletePreset (const PresetInfo& p)
{
    presets.remove (p);
    selectedName = {};
    refresh();
}

void PresetPage::loadRow (int row)
{
    if (row < 0 || row >= (int) shown.size()) return;
    const auto p = presets.all()[(size_t) shown[(size_t) row]];
    list.selectRow (row);
    list.scrollToEnsureRowIsOnscreen (row);
    if (presets.load (p))
    {
        list.repaint();
        if (onPresetLoaded) onPresetLoaded();
    }
}

void PresetPage::step (int delta)
{
    if (shown.empty()) return;
    const int cur = list.getSelectedRow();
    const int n = (int) shown.size();
    loadRow (cur < 0 ? 0 : (cur + delta + n) % n);
}

void PresetPage::doSave()
{
    const auto name = nameEd.getText().trim();
    if (name.isEmpty()) { flash (saveB, "Name?"); nameEd.grabKeyboardFocus(); return; }
    if (presets.indexOf (name) >= 0 && ! saveArmed)
    {
        saveArmed = true;
        saveB.setButtonText ("Replace?");
        saveB.setTooltip ("\"" + name + "\" already exists. Click again to replace it.");
        startTimer (4000);
        return;
    }
    disarm();
    const auto idx = presets.indexOf (name);
    const bool fav = idx >= 0 && presets.all()[(size_t) idx].favorite;
    if (presets.save (name, PresetManager::parseTags (tagsEd.getText()), fav))
    {
        selectedName = name;
        refresh();
        selectByName (name);
        flash (saveB, "Saved");
    }
    else flash (saveB, "Error");
}

void PresetPage::flash (juce::TextButton& b, const juce::String& t)
{
    b.setButtonText (t);
    startTimer (1500);
}

void PresetPage::disarm()
{
    saveArmed = false;
    saveB.setButtonText ("Save");
    saveB.setTooltip ("Save the current pattern and every setting as a preset, with the name and tags typed on the left. If the name exists, click again (Replace?) to overwrite it.");
    setTagsB.setButtonText ("Tag");
    stopTimer();
}

void PresetPage::timerCallback() { disarm(); }
