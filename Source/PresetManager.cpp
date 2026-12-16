#include "PresetManager.h"
#include "PluginProcessor.h"
#include <BinaryData.h>

static const char* kTag = "SEQPIGPRESET";
static const char* kExt = ".seqp";

juce::File PresetManager::folder()
{
   #if JUCE_MAC
    auto base = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Library/Application Support");
   #else
    auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
   #endif
    auto dir = base.getChildFile ("SEQ-P").getChildFile ("Presets");
    dir.createDirectory();
    return dir;
}

juce::StringArray PresetManager::parseTags (const juce::String& text)
{
    juce::StringArray out;
    for (auto t : juce::StringArray::fromTokens (text, ",", ""))
    {
        t = t.trim().toLowerCase();
        if (t.isNotEmpty() && ! out.contains (t)) out.add (t);
    }
    return out;
}

void PresetManager::rescan()
{
    presets.clear();
    for (const auto& f : folder().findChildFiles (juce::File::findFiles, false, juce::String ("*") + kExt))
    {
        auto xml = juce::XmlDocument::parse (f);
        if (xml == nullptr || ! xml->hasTagName (kTag)) continue;
        PresetInfo p;
        p.file = f;
        p.name = xml->getStringAttribute ("name", f.getFileNameWithoutExtension());
        p.tags = parseTags (xml->getStringAttribute ("tags"));
        p.favorite = xml->getBoolAttribute ("favorite");
        presets.push_back (p);
    }
    // A-Z (favourites stay in place; the Favs filter shows only them)
    std::sort (presets.begin(), presets.end(), [] (const PresetInfo& a, const PresetInfo& b)
    {
        return a.name.compareNatural (b.name) < 0;
    });
}

juce::StringArray PresetManager::allTags() const
{
    juce::StringArray tags;
    for (auto& p : presets) for (auto& t : p.tags) tags.addIfNotAlreadyThere (t);
    tags.sortNatural();
    return tags;
}

int PresetManager::indexOf (const juce::String& name) const
{
    for (size_t i = 0; i < presets.size(); ++i)
        if (presets[i].name.equalsIgnoreCase (name.trim())) return (int) i;
    return -1;
}

bool PresetManager::writePreset (const juce::String& name, const juce::StringArray& tags, bool favorite,
                                 std::unique_ptr<juce::XmlElement> state)
{
    juce::File file;
    if (auto i = indexOf (name); i >= 0) file = presets[(size_t) i].file;     // overwrite the existing one
    else file = folder().getChildFile (juce::File::createLegalFileName (name) + kExt).getNonexistentSibling();

    juce::XmlElement root (kTag);
    root.setAttribute ("version", 1);
    root.setAttribute ("name", name);
    root.setAttribute ("tags", tags.joinIntoString (", "));
    root.setAttribute ("favorite", favorite);
    if (state != nullptr) root.addChildElement (state.release());
    return root.writeTo (file);
}

bool PresetManager::save (const juce::String& rawName, const juce::StringArray& tags, bool favorite)
{
    const auto name = rawName.trim();
    if (name.isEmpty()) return false;
    if (! writePreset (name, tags, favorite, proc.makeStateXml (false))) return false;
    proc.setPresetName (name);
    rescan();
    return true;
}

void PresetManager::installFactoryPresets()
{
    auto marker = folder().getChildFile (".factory-presets-v14");   // new version: (re)write the factory presets
    if (marker.existsAsFile()) return;
    rescan();

    // Replace the previous factory presets (their names may have changed). Your own presets are kept,
    // and factory presets you made favourites stay favourites if the name is the same.
    juce::StringArray favourites;
    for (const auto& p : presets)
        if (p.tags.contains ("factory"))
        {
            if (p.favorite) favourites.add (p.name);
            p.file.deleteFile();
        }
    // Presets used to be ".seqpig" files: the factory ones are replaced below, your own get the new extension.
    for (const auto& f : folder().findChildFiles (juce::File::findFiles, false, "*.seqpig"))
    {
        auto xml = juce::XmlDocument::parse (f);
        if (xml != nullptr && xml->getStringAttribute ("tags").contains ("factory"))
        {
            if (xml->getBoolAttribute ("favorite")) favourites.add (xml->getStringAttribute ("name"));
            f.deleteFile();
        }
        else f.moveFileTo (f.withFileExtension ("seqp").getNonexistentSibling());
    }

    // The factory presets are the .seqp files in the FactoryPresets folder of the source, built into the plugin.
    for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
    {
        const juce::String fileName (BinaryData::originalFilenames[i]);
        if (! fileName.endsWithIgnoreCase (".seqp")) continue;
        int size = 0;
        const char* data = BinaryData::getNamedResource (BinaryData::namedResourceList[i], size);
        if (data == nullptr || size <= 0) continue;
        auto xml = juce::parseXML (juce::String::fromUTF8 (data, size));
        if (xml == nullptr) continue;
        if (favourites.contains (xml->getStringAttribute ("name"))) xml->setAttribute ("favorite", 1);
        xml->writeTo (folder().getChildFile (juce::File::createLegalFileName (fileName)));
    }
    rescan();
    marker.replaceWithText ("Factory presets were installed. Delete this file to install them again.\n");
}

bool PresetManager::load (const PresetInfo& p)
{
    auto xml = juce::XmlDocument::parse (p.file);
    if (xml == nullptr || ! xml->hasTagName (kTag)) return false;
    auto* state = xml->getChildElement (0);
    if (state == nullptr || ! proc.applyStateXml (*state)) return false;
    proc.setPresetName (p.name);
    return true;
}

bool PresetManager::remove (const PresetInfo& p)
{
    const bool ok = p.file.moveToTrash() || p.file.deleteFile();
    if (ok && proc.getPresetName().equalsIgnoreCase (p.name)) proc.setPresetName ({});
    rescan();
    return ok;
}

bool PresetManager::writeMeta (const PresetInfo& p)
{
    auto xml = juce::XmlDocument::parse (p.file);
    if (xml == nullptr || ! xml->hasTagName (kTag)) return false;
    xml->setAttribute ("name", p.name);
    xml->setAttribute ("tags", p.tags.joinIntoString (", "));
    xml->setAttribute ("favorite", p.favorite);
    return xml->writeTo (p.file);
}

bool PresetManager::setFavorite (const PresetInfo& p, bool fav)
{
    auto copy = p; copy.favorite = fav;
    const bool ok = writeMeta (copy);
    rescan();
    return ok;
}

juce::String PresetManager::rename (const PresetInfo& p, const juce::String& rawName)
{
    const auto name = rawName.trim();
    if (name.isEmpty()) return "Type a name.";
    if (name == p.name) return {};
    if (auto i = indexOf (name); i >= 0 && presets[(size_t) i].file != p.file) return "There is already a preset called " + presets[(size_t) i].name + ".";
    auto copy = p; copy.name = name;
    if (! writeMeta (copy)) return "Couldn't write the preset file.";
    auto target = folder().getChildFile (juce::File::createLegalFileName (name) + kExt);   // the file gets the new name too
    if (target.getFullPathName() != p.file.getFullPathName())
    {
        const bool sameFile = target.getFullPathName().equalsIgnoreCase (p.file.getFullPathName());   // only the case changes
        if (target.existsAsFile() && ! sameFile) target = target.getNonexistentSibling();
        p.file.moveFileTo (target);
    }
    if (proc.getPresetName().equalsIgnoreCase (p.name)) proc.setPresetName (name);
    rescan();
    return {};
}

bool PresetManager::setTags (const PresetInfo& p, const juce::StringArray& tags)
{
    auto copy = p; copy.tags = tags;
    const bool ok = writeMeta (copy);
    rescan();
    return ok;
}
