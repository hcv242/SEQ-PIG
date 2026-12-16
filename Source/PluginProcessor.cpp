#include "PluginProcessor.h"
#include "MidiLoop.h"
#include <map>
#include "PluginEditor.h"

using namespace seqpig;

static juce::StringArray toArray (const std::vector<const char*>& v)
{
    juce::StringArray a;
    for (auto* s : v) a.add (s);
    return a;
}

juce::StringArray SeqPigProcessor::ccNumberNames()
{
    // "Off", then "0".."127" with the usual names for the common controllers
    static const std::map<int, const char*> named { { 1, "Mod Wheel" }, { 2, "Breath" }, { 4, "Foot" }, { 5, "Glide Time" },
        { 7, "Volume" }, { 8, "Balance" }, { 10, "Pan" }, { 11, "Expression" }, { 64, "Sustain" }, { 65, "Portamento" },
        { 71, "Resonance" }, { 72, "Release" }, { 73, "Attack" }, { 74, "Cutoff" }, { 75, "Decay" }, { 76, "Vibrato Rate" },
        { 77, "Vibrato Depth" }, { 91, "Reverb" }, { 93, "Chorus" }, { 94, "Detune" }, { 95, "Phaser" } };
    juce::StringArray names { "Off" };
    for (int n = 0; n < 128; ++n)
    {
        auto it = named.find (n);
        names.add (juce::String (n) + (it != named.end() ? juce::String (" ") + it->second : juce::String()));
    }
    return names;
}

juce::AudioProcessorValueTreeState::ParameterLayout SeqPigProcessor::createLayout()
{
    using namespace juce;
    juce::StringArray scaleNames;
    for (auto& s : SCALES) scaleNames.add (s.name);

    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "mode", 1 }, "Mode", StringArray { "Seq", "Arp" }, 0));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "arppat", 1 }, "Arp Pattern", toArray (ARP_NAMES), 1));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "playmode", 1 }, "Play Mode", toArray (PLAY_NAMES), 2));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "rate", 1 }, "Rate", toArray (RATE_NAMES), 4));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "dir", 1 }, "Direction", toArray (DIR_NAMES), 0));
    p.push_back (std::make_unique<AudioParameterInt> (ParameterID { "len", 1 }, "Length", 1, seqpig::NSTEPS, 16));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "swing", 1 }, "Swing", NormalisableRange<float> (50.0f, 75.0f, 1.0f), 50.0f,
                                                        AudioParameterFloatAttributes().withLabel ("%")));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "velpct", 1 }, "Vel Blend", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f,
                                                        AudioParameterFloatAttributes().withLabel ("%")));
    p.push_back (std::make_unique<AudioParameterInt> (ParameterID { "reset", 1 }, "Reset", 0, 64, 0));
    p.push_back (std::make_unique<AudioParameterInt> (ParameterID { "transpose", 1 }, "Transpose", -24, 24, 0));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "snap", 1 }, "Snap to Scale", true));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "scale", 1 }, "Scale", scaleNames, 0));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "autoregen", 1 }, "Auto Regen", toArray (REGEN_NAMES), 0));
    for (int c = 0; c < seqpig::NCC; ++c)                        // one CC number per CC track; tracks 2-4 start on 71, 1, 10
        p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ccParamId (c), 1 },
            c == 0 ? juce::String ("CC Number") : "CC " + juce::String (c + 1) + " Number", ccNumberNames(), c == 0 ? 0 : (int) std::array<int, 4> {{0, 72, 2, 11}}[(size_t) c]));
    return { p.begin(), p.end() };
}

SeqPigProcessor::SeqPigProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    for (auto& a : shownPos) a.store (-1);
}

void SeqPigProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const juce::SpinLock::ScopedLockType l (patternLock);
    scheduler.prepare (sampleRate);
    midiIn.reserve (256);
    passThrough.ensureSize (2048);
    midiOut.reserve (512);
    juce::ignoreUnused (samplesPerBlock);
}

void SeqPigProcessor::readParams()
{
    auto get = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    auto& P = pattern.P;
    P.mode       = (int) get ("mode");
    P.arppat     = (int) get ("arppat");
    P.playmode   = (int) get ("playmode");
    P.rate       = (int) get ("rate");
    P.dir        = (int) get ("dir");
    P.len        = (int) get ("len");
    P.swing      = get ("swing");
    P.velpct     = get ("velpct");
    P.resetsteps = (int) get ("reset");
    P.transpose  = (int) get ("transpose");
    P.snap       = get ("snap") > 0.5f;
    P.scale      = (int) get ("scale");
    for (int c = 0; c < seqpig::NCC; ++c) P.ccnum[(size_t) c] = (int) get (ccParamId (c).toRawUTF8()) - 1;   // choice 0 = Off
    P.autoregen  = (int) get ("autoregen");
}

void SeqPigProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    buffer.clear();   // MIDI only: no audio output
    const int numSamples = buffer.getNumSamples();

    // host transport
    HostInfo host;
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            host.playing = pos->getIsPlaying();
            if (auto bpm = pos->getBpm()) { host.bpm = *bpm; lastBpm.store (*bpm); }
            if (auto ppq = pos->getPpqPosition()) { host.ppq = *ppq; host.ppqValid = true; }
            host.looping = pos->getIsLooping();
            if (auto lp = pos->getLoopPoints()) { host.loopStart = lp->ppqStart; host.loopEnd = lp->ppqEnd; }
        }
    }

    // split incoming MIDI: notes drive the sequencer, everything else passes through
    midiIn.clear();
    passThrough.clear();
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (m.isNoteOn())       { midiIn.push_back ({ meta.samplePosition, m.getNoteNumber(), (int) m.getVelocity() }); outChannel = m.getChannel(); }
        else if (m.isNoteOff()) midiIn.push_back ({ meta.samplePosition, m.getNoteNumber(), 0 });
        else                    passThrough.addEvent (m, meta.samplePosition);
    }

    midiOut.clear();
    {
        const juce::SpinLock::ScopedLockType l (patternLock);
        readParams();
        scheduler.process (numSamples, host, midiIn, midiOut);
        if (scheduler.patternChanged) { scheduler.patternChanged = false; ++patternVersion; }
        running.store (scheduler.isRunning());
        auto pos = scheduler.playPos();
        for (int i = 0; i < NL; ++i) shownPos[(size_t) i].store (pos[(size_t) i]);
    }

    midi.swapWith (passThrough);
    for (const auto& e : midiOut)
    {
        const int s = juce::jlimit (0, juce::jmax (0, numSamples - 1), e.sample);
        if (e.cc)           midi.addEvent (juce::MidiMessage::controllerEvent (outChannel, e.note, e.vel), s);
        else if (e.vel > 0) midi.addEvent (juce::MidiMessage::noteOn (outChannel, e.note, (juce::uint8) e.vel), s);
        else           midi.addEvent (juce::MidiMessage::noteOff (outChannel, e.note), s);
    }
}

juce::String SeqPigProcessor::loadMidiLoop (const juce::File& file)
{
    const auto st = midiloop::importFile (file);
    if (! st.ok) return st.error;
    {
        const juce::SpinLock::ScopedLockType l (patternLock);
        pattern.pushHist();                        // Undo brings the previous pattern back
        pattern.initLanes();
        for (int i = 0; i < seqpig::NSTEPS && i < 32; ++i)
        {
            pattern.setStep (seqpig::L_ON, i, st.on[(size_t) i]);
            pattern.setStep (seqpig::L_PITCH, i, st.pitch[(size_t) i]);
            pattern.setStep (seqpig::L_OCT, i, st.oct[(size_t) i]);
            pattern.setStep (seqpig::L_VEL, i, juce::jmax (1, st.vel[(size_t) i]));
            pattern.setStep (seqpig::L_PROB, i, 100);
            pattern.setStep (seqpig::L_GATE, i, st.gate[(size_t) i]);
        }
        for (int l = 0; l < seqpig::NL; ++l) { pattern.amt[(size_t) l] = 0; pattern.div[(size_t) l] = 1; pattern.llen[(size_t) l] = st.length; }
        ++patternVersion;
    }
    auto set = [this] (const char* id, float v) { if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v)); };
    set ("mode", 0); set ("playmode", 0); set ("len", (float) st.length); set ("snap", 0); set ("scale", 0); set ("autoregen", 0);
    setPresetName (midiloop::cleanName (file.getFileNameWithoutExtension()));
    return {};
}

bool SeqPigProcessor::exportMidiLoop (const juce::File& file, int* stepsWritten)
{
    seqpig::Pattern copy;
    { const juce::SpinLock::ScopedLockType l (patternLock); readParams(); copy = pattern; }   // current settings
    return midiloop::exportFile (copy, lastBpm.load(), file, stepsWritten);
}

juce::String SeqPigProcessor::midiLoopFileName() const
{
    const auto name = getPresetName();
    return juce::File::createLegalFileName ((name.isEmpty() ? juce::String ("SEQ-P loop") : name + " SEQ-P") + ".mid");
}

// The pattern is stored next to the parameters, so it is saved with the Live set and in presets.
std::unique_ptr<juce::XmlElement> SeqPigProcessor::makeStateXml (bool withPresetName)
{
    auto state = apvts.copyState();
    juce::String pat;
    {
        const juce::SpinLock::ScopedLockType l (patternLock);
        for (double v : pattern.getState())   // whole numbers as they are, curve positions/bends with 4 decimals
            pat << (v == std::floor (v) ? juce::String ((int) v) : juce::String (v, 4).trimCharactersAtEnd ("0")) << " ";
    }
    state.setProperty ("pattern", pat.trim(), nullptr);
    state.removeProperty ("presetName", nullptr);
    if (withPresetName) state.setProperty ("presetName", getPresetName(), nullptr);
    return state.createXml();
}

bool SeqPigProcessor::applyStateXml (const juce::XmlElement& xml)
{
    if (! xml.hasTagName (apvts.state.getType())) return false;
    auto state = juce::ValueTree::fromXml (xml);
    const auto pat = state.getProperty ("pattern").toString();
    if (state.hasProperty ("presetName")) setPresetName (state.getProperty ("presetName").toString());
    state.removeProperty ("pattern", nullptr);
    state.removeProperty ("presetName", nullptr);
    apvts.replaceState (state);

    juce::StringArray tokens;
    tokens.addTokens (pat, " ", "");
    std::vector<double> values;
    for (auto& t : tokens) if (t.isNotEmpty()) values.push_back (t.getDoubleValue());
    const juce::SpinLock::ScopedLockType l (patternLock);
    pattern.setState (values);
    ++patternVersion;
    return true;
}

void SeqPigProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = makeStateXml (true))
        copyXmlToBinary (*xml, destData);
}

void SeqPigProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        applyStateXml (*xml);
}

juce::AudioProcessorEditor* SeqPigProcessor::createEditor() { return new SeqPigEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SeqPigProcessor(); }
