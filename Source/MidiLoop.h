#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include "SeqEngine.h"

// MIDI loop import / export.
//
// Import (same rules as the bassline presets):
//   - starts at the bar of the first note, reads up to 32 sixteenth steps (16 if the line fits in one bar)
//   - note starts snap to the nearest 16th; one note per step (the lowest if several start together)
//   - pitch is relative to the key in the file name (e.g. "..._A.mid"), or the lowest note, one octave lower
//   - overlapping notes = legato slide: the first note's gate reaches just past the next note (Poly play mode)
//   - notes longer than 2 steps continue as ties (same pitch, overlapping gate) on the following steps
// Export renders what the engine plays (gates, slides, ties, swing, CC) as if C3 (60) is held.
namespace midiloop
{
    struct Steps
    {
        bool ok = false;
        int length = 16;                                 // 16 or 32
        std::array<int, 32> on {}, pitch {}, oct {}, vel {}, gate {};
        juce::String error;
    };

    Steps importFile (const juce::File& file);
    Steps importMidi (const juce::MidiFile& midi, const juce::String& fileName);

    // Writes the current pattern as a MIDI file. Returns false on failure.
    // steps (out) = how many steps were written (one full cycle of every track, max 128).
    bool exportFile (const seqpig::Pattern& pattern, double bpm, const juce::File& file, int* stepsWritten = nullptr);
    juce::MidiFile render (const seqpig::Pattern& pattern, double bpm, int* stepsWritten = nullptr);

    juce::String cleanName (juce::String fileStem);      // "ASS002_124bpm_01_Bass_C" -> "124 01 Bass C"
}
