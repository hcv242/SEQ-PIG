#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

class SeqPigProcessor;

// One preset file on disk (".seqp", XML): name, tags, favourite flag and the full plugin state.
struct PresetInfo
{
    juce::File file;
    juce::String name;
    juce::StringArray tags;
    bool favorite = false;
};

// Presets live in one folder:
//   macOS:   ~/Library/Application Support/SEQ-P/Presets
//   Windows: %APPDATA%\SEQ-P\Presets
// Message thread only.
class PresetManager
{
public:
    explicit PresetManager (SeqPigProcessor& p) : proc (p) { installFactoryPresets(); rescan(); }

    // Writes the built-in presets once (marker file in the folder), never overwriting the user's files.
    void installFactoryPresets();

    static juce::File folder();
    static juce::StringArray parseTags (const juce::String& commaSeparated);

    void rescan();
    const std::vector<PresetInfo>& all() const { return presets; }
    juce::StringArray allTags() const;                 // every tag in use, sorted
    int indexOf (const juce::String& name) const;      // -1 if none (case-insensitive)

    bool save (const juce::String& name, const juce::StringArray& tags, bool favorite);
    bool load (const PresetInfo&);
    bool remove (const PresetInfo&);                   // moves the file to the Trash / Recycle Bin
    bool setFavorite (const PresetInfo&, bool);
    bool setTags (const PresetInfo&, const juce::StringArray&);
    juce::String rename (const PresetInfo&, const juce::String& newName);   // empty = done, otherwise why not

private:
    static bool writeMeta (const PresetInfo&);
    bool writePreset (const juce::String& name, const juce::StringArray& tags, bool favorite, std::unique_ptr<juce::XmlElement> state);
    SeqPigProcessor& proc;
    std::vector<PresetInfo> presets;
};
