#include "PresetManager.h"
#include "PluginProcessor.h"
#include "FactoryPresets.h"
#include "Basslines.h"

static const char* kTag = "SEQPIGPRESET";
static const char* kExt = ".seqpig";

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
    auto marker = folder().getChildFile (".factory-presets-v10");   // new version: (re)write the factory presets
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
    rescan();

    SeqPigProcessor tmp;   // build each preset in a scratch instance, never in the playing one
    auto set = [&tmp] (const char* id, float plainValue)
    {
        if (auto* prm = tmp.apvts.getParameter (id))
            prm->setValueNotifyingHost (prm->convertTo0to1 (plainValue));
    };
    for (const auto& fp : FACTORY_PRESETS)
    {
        int scaleIdx = 0;
        for (size_t i = 0; i < seqpig::SCALES.size(); ++i)
            if (juce::String (seqpig::SCALES[i].name) == fp.scale) scaleIdx = (int) i;
        set ("mode", 0); set ("playmode", 0); set ("rate", 4); set ("dir", 0); set ("len", 16);   // playmode 0 = Poly
        set ("swing", 50); set ("velpct", (float) fp.velpct); set ("reset", 0); set ("transpose", 0);
        set ("snap", 1); set ("scale", (float) scaleIdx); set ("autoregen", 0); set ("ccnum", 0);
        {
            auto& pt = tmp.pattern;
            pt.initLanes();
            const std::pair<int, const std::array<int, 16>*> lanes[] { { seqpig::L_ON, &fp.on }, { seqpig::L_PITCH, &fp.pitch },
                { seqpig::L_OCT, &fp.oct }, { seqpig::L_VEL, &fp.vel }, { seqpig::L_PROB, &fp.prob }, { seqpig::L_GATE, &fp.gate } };
            for (const auto& [lane, values] : lanes)
                for (int i = 0; i < 16; ++i)   // built-in presets are 16 steps
                    pt.setStep (lane, i, (*values)[(size_t) i]);
        }
        writePreset (fp.name, parseTags (fp.tags), favourites.contains (fp.name), tmp.makeStateXml (false));
    }
    for (const auto& gp : GENERATIVE_PRESETS)
    {
        int scaleIdx = 0;
        for (size_t i = 0; i < seqpig::SCALES.size(); ++i)
            if (juce::String (seqpig::SCALES[i].name) == gp.scale) scaleIdx = (int) i;
        set ("mode", 0); set ("playmode", (float) gp.playmode); set ("rate", (float) gp.rate); set ("dir", (float) gp.dir);
        set ("len", 16); set ("swing", (float) gp.swing); set ("velpct", (float) gp.velpct); set ("reset", 0);
        set ("transpose", 0); set ("snap", 1); set ("scale", (float) scaleIdx); set ("autoregen", (float) gp.autoregen);
        set ("ccnum", 0);
        {
            auto& pt = tmp.pattern;
            pt.initLanes();
            const std::pair<int, const std::array<int, 16>*> lanes[] { { seqpig::L_ON, &gp.on }, { seqpig::L_PITCH, &gp.pitch },
                { seqpig::L_OCT, &gp.oct }, { seqpig::L_VEL, &gp.vel }, { seqpig::L_PROB, &gp.prob }, { seqpig::L_GATE, &gp.gate } };
            for (const auto& [lane, values] : lanes)
                for (int i = 0; i < 16; ++i)   // built-in presets are 16 steps
                    pt.setStep (lane, i, (*values)[(size_t) i]);
            for (int l = 0; l < seqpig::NL; ++l)
            {
                pt.amt[(size_t) l]  = gp.amt[(size_t) l];
                pt.div[(size_t) l]  = gp.div[(size_t) l];
                pt.llen[(size_t) l] = gp.llen[(size_t) l];
            }
            for (int i = 0; i < 16; ++i) pt.lock[(size_t) i] = gp.lock[(size_t) i];
            pt.P.autoregen = gp.autoregen;
        }
        writePreset (gp.name, parseTags (gp.tags), favourites.contains (gp.name), tmp.makeStateXml (false));
    }
    // Basslines from MIDI: Poly play mode (slides = overlapping notes), Chromatic with Snap off (notes exactly as written),
    // 16 or 32 steps, no randomness.
    for (const auto& bl : BASSLINE_PRESETS)
    {
        set ("mode", 0); set ("playmode", 0); set ("rate", 4); set ("dir", 0); set ("len", (float) bl.length);
        set ("swing", 50); set ("velpct", 100); set ("reset", 0); set ("transpose", 0); set ("snap", 0);
        set ("scale", 0); set ("autoregen", 0); set ("ccnum", 0);
        {
            auto& pt = tmp.pattern;
            pt.initLanes();
            for (int i = 0; i < seqpig::NSTEPS && i < 32; ++i)
            {
                pt.setStep (seqpig::L_ON, i, bl.on[(size_t) i]);
                pt.setStep (seqpig::L_PITCH, i, bl.pitch[(size_t) i]);
                pt.setStep (seqpig::L_OCT, i, (int) bl.oct3[(size_t) i] - 3);
                pt.setStep (seqpig::L_VEL, i, juce::jmax (1, (int) bl.vel[(size_t) i]));
                pt.setStep (seqpig::L_PROB, i, 100);
                pt.setStep (seqpig::L_GATE, i, bl.gate[(size_t) i]);
            }
            for (int l = 0; l < seqpig::NL; ++l) { pt.amt[(size_t) l] = 0; pt.div[(size_t) l] = 1; pt.llen[(size_t) l] = bl.length; }
            pt.P.autoregen = 0;
        }
        writePreset (bl.name, parseTags (bl.tags), favourites.contains (bl.name), tmp.makeStateXml (false));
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

bool PresetManager::setTags (const PresetInfo& p, const juce::StringArray& tags)
{
    auto copy = p; copy.tags = tags;
    const bool ok = writeMeta (copy);
    rescan();
    return ok;
}
