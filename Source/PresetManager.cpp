#include "PresetManager.h"
#include "PluginProcessor.h"

static const char* kTag = "SEQPIGPRESET";
static const char* kExt = ".seqpig";

juce::File PresetManager::folder()
{
   #if JUCE_MAC
    auto base = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Library/Application Support");
   #else
    auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
   #endif
    auto dir = base.getChildFile ("SEQ PIG").getChildFile ("Presets");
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
    // favourites first, then A-Z
    std::sort (presets.begin(), presets.end(), [] (const PresetInfo& a, const PresetInfo& b)
    {
        if (a.favorite != b.favorite) return a.favorite;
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

bool PresetManager::save (const juce::String& rawName, const juce::StringArray& tags, bool favorite)
{
    const auto name = rawName.trim();
    if (name.isEmpty()) return false;

    juce::File file;
    if (auto i = indexOf (name); i >= 0) file = presets[(size_t) i].file;     // overwrite the existing one
    else file = folder().getChildFile (juce::File::createLegalFileName (name) + kExt).getNonexistentSibling();

    juce::XmlElement root (kTag);
    root.setAttribute ("version", 1);
    root.setAttribute ("name", name);
    root.setAttribute ("tags", tags.joinIntoString (", "));
    root.setAttribute ("favorite", favorite);
    if (auto state = proc.makeStateXml (false)) root.addChildElement (state.release());
    if (! root.writeTo (file)) return false;

    proc.setPresetName (name);
    rescan();
    return true;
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

bool PresetManager::setTags (const PresetInfo& p, const juce::StringArray& tags)
{
    auto copy = p; copy.tags = tags;
    const bool ok = writeMeta (copy);
    rescan();
    return ok;
}
