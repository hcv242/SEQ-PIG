#include "MidiLoop.h"
#include <cmath>
#include <map>
#include <numeric>
#include <cstring>

namespace midiloop
{
using namespace seqpig;

// Round half to even, like the converter that made the bassline presets (Python's round()).
static double roundEven (double x) { return std::nearbyint (x); }

juce::String cleanName (juce::String s)
{
    s = s.replace ("ass002_", "", true).replace ("bpm", "", true).replace ("_", " ");
    while (s.contains ("  ")) s = s.replace ("  ", " ");
    return s.trim();
}

// Key from the file name: the first token that is a note name (A, C#, Bb, Dm, F#min...), or -1.
static int keyFromName (const juce::String& stem)
{
    juce::StringArray tokens;
    tokens.addTokens (stem, "_ -", "");
    for (auto t : tokens)
    {
        t = t.trim();
        if (t.isEmpty()) continue;
        static const int base[] = { 9, 11, 0, 2, 4, 5, 7 };   // A B C D E F G
        const juce::juce_wchar c = t[0];
        if (c < 'A' || c > 'G') continue;
        int pc = base[c - 'A'], i = 1;
        if (i < t.length() && t[i] == '#') { ++pc; ++i; }
        else if (i < t.length() && t[i] == 'b') { --pc; ++i; }
        const auto rest = t.substring (i);
        if (rest.isEmpty() || rest == "m" || rest == "min" || rest == "maj" || rest == "M")
            return (pc % 12 + 12) % 12;
    }
    return -1;
}

struct Note { double start, end; int pitch, vel; };
static Steps importNotes (std::vector<std::array<double, 4>> raw, int ppq, const juce::String& fileName);

// Reads note events straight from the file bytes (Standard MIDI File, any format), pairing each note-off
// with the oldest open note of the same pitch in that track. Returns false if it isn't a MIDI file.
static bool readNotes (const juce::MemoryBlock& data, int& ppq, std::vector<std::array<double, 4>>& raw)
{
    const auto* d = static_cast<const uint8_t*> (data.getData());
    const size_t n = data.getSize();
    auto be32 = [&] (size_t i) { return (uint32_t) d[i] << 24 | (uint32_t) d[i + 1] << 16 | (uint32_t) d[i + 2] << 8 | d[i + 3]; };
    auto be16 = [&] (size_t i) { return (uint32_t) d[i] << 8 | d[i + 1]; };
    if (n < 14 || std::memcmp (d, "MThd", 4) != 0) return false;
    const size_t hl = be32 (4);
    const int ntr = (int) be16 (10);
    ppq = (int) be16 (12);
    if (ppq & 0x8000) return false;                        // SMPTE time
    size_t i = 8 + hl;
    auto readVar = [&] (size_t& j) { uint32_t v = 0; while (j < n) { const uint8_t b = d[j++]; v = (v << 7) | (b & 0x7F); if (b < 0x80) break; } return v; };
    for (int t = 0; t < ntr && i + 8 <= n; ++t)
    {
        if (std::memcmp (d + i, "MTrk", 4) != 0) break;
        const size_t end = std::min (n, i + 8 + (size_t) be32 (i + 4));
        size_t j = i + 8; double tick = 0; uint8_t rs = 0;
        std::map<int, std::vector<std::pair<double, int>>> open;
        while (j < end)
        {
            tick += readVar (j);
            if (j >= end) break;
            const uint8_t st = d[j];
            if (st == 0xFF) { j += 2; const uint32_t l = readVar (j); j += l; continue; }
            if (st == 0xF0 || st == 0xF7) { ++j; const uint32_t l = readVar (j); j += l; continue; }
            if (st & 0x80) { rs = st; ++j; }
            const int ev = rs & 0xF0;
            int a = 0, b = 0;
            if (ev == 0x80 || ev == 0x90 || ev == 0xA0 || ev == 0xB0 || ev == 0xE0) { if (j + 1 >= end) break; a = d[j]; b = d[j + 1]; j += 2; }
            else { if (j >= end) break; a = d[j]; j += 1; }
            if (ev == 0x90 && b > 0) open[a].push_back ({ tick, b });
            else if (ev == 0x80 || (ev == 0x90 && b == 0))
            {
                auto& v = open[a];
                if (! v.empty()) { raw.push_back ({ v.front().first, tick, (double) a, (double) v.front().second }); v.erase (v.begin()); }
            }
        }
        for (auto& [p, v] : open)
            for (auto& [st, vel] : v) raw.push_back ({ st, st + ppq / 4, (double) p, (double) vel });
        i = end;
    }
    return true;
}

Steps importFile (const juce::File& file)
{
    Steps out;
    juce::MemoryBlock data;
    int ppq = 96;
    std::vector<std::array<double, 4>> raw;
    if (! file.loadFileAsData (data) || ! readNotes (data, ppq, raw)) { out.error = "Not a MIDI file: " + file.getFileName(); return out; }
    return importNotes (raw, ppq, file.getFileNameWithoutExtension());
}

Steps importMidi (const juce::MidiFile& midi, const juce::String& fileName)
{
    juce::MemoryOutputStream mo;
    midi.writeTo (mo);
    std::vector<std::array<double, 4>> raw;
    int ppq = 96;
    if (! readNotes (mo.getMemoryBlock(), ppq, raw)) { Steps s; s.error = "Not a MIDI file."; return s; }
    return importNotes (raw, ppq, fileName);
}

Steps importNotes (std::vector<std::array<double, 4>> raw, int ppq, const juce::String& fileName)
{
    Steps out;
    std::sort (raw.begin(), raw.end());
    if (raw.empty()) { out.error = "No notes in this MIDI file."; return out; }

    const double s16 = ppq / 4.0;
    std::vector<Note> ev;
    for (auto& r : raw)
    {
        const double q = roundEven (r[0] / s16), len = std::max (0.05, std::min (64.0, (r[1] - r[0]) / s16));
        ev.push_back ({ q, q + len, (int) r[2], (int) r[3] });
    }
    double first = 1e18; for (auto& e : ev) first = std::min (first, e.start);
    const double off = std::floor (first / 16) * 16;        // start at the bar of the first note
    std::map<int, Note> by;                                  // one note per step: the lowest pitch
    for (auto e : ev)
    {
        e.start -= off; e.end -= off;
        if (e.start < 0 || e.start >= 32) continue;
        const int k = (int) e.start;
        auto it = by.find (k);
        if (it == by.end() || e.pitch < it->second.pitch) by[k] = e;
    }
    std::vector<Note> mono; for (auto& [k, e] : by) mono.push_back (e);
    if (mono.empty()) { out.error = "No notes in the first 32 steps."; return out; }

    double maxEnd = 0; int lo = 127, hi = 0;
    for (auto& e : mono) { maxEnd = std::max (maxEnd, e.end); lo = std::min (lo, e.pitch); hi = std::max (hi, e.pitch); }
    const int L = maxEnd <= 16.01 ? 16 : 32;
    int pc = keyFromName (fileName);
    if (pc < 0) pc = lo % 12;
    int R = lo - (((lo - pc) % 12) + 12) % 12;               // that key, at or below the lowest note
    while (hi - R > 47 && lo - (R + 12) >= -24) R += 12;

    out.length = L;
    for (int i = 0; i < 32; ++i) { out.on[(size_t) i] = 0; out.pitch[(size_t) i] = 0; out.oct[(size_t) i] = 0; out.vel[(size_t) i] = 100; out.gate[(size_t) i] = 50; }
    const size_t n = mono.size();
    for (size_t i = 0; i < n; ++i)
    {
        const auto& m = mono[i];
        const double ns = i + 1 < n ? mono[i + 1].start : mono[0].start + L;   // the last note wraps to the first
        double end = m.end > ns + 0.04 ? ns + 0.15 : std::min (m.end, ns);     // overlap = slide (or tie)
        int d = m.pitch - R - 12;                                              // one octave lower
        while (d < -36) d += 12;
        while (d > 48) d -= 12;
        int o = juce::jlimit (-3, 3, (int) std::floor (d / 12.0)), pt = d - 12 * o;
        if (pt > 12) { pt -= 12; ++o; }
        int k = (int) m.start; double remaining = end - m.start;
        while (remaining > 2.0 && k + 1 < 32 && out.on[(size_t) k + 1] == 0 && by.find (k + 1) == by.end())
        {
            out.on[(size_t) k] = 1; out.pitch[(size_t) k] = pt; out.oct[(size_t) k] = o; out.vel[(size_t) k] = m.vel; out.gate[(size_t) k] = 115;
            ++k; remaining -= 1.0;
        }
        out.on[(size_t) k] = 1; out.pitch[(size_t) k] = pt; out.oct[(size_t) k] = o; out.vel[(size_t) k] = m.vel;
        out.gate[(size_t) k] = (int) std::max (5.0, std::min (200.0, roundEven (remaining * 100)));
    }
    // a 32-step line whose second half repeats the first exactly becomes 16 steps
    if (out.length == 32)
    {
        bool same = true;
        for (int i = 0; i < 16 && same; ++i)
        {
            const size_t a = (size_t) i, b = (size_t) i + 16;
            same = out.on[a] == out.on[b]
                && (out.on[a] == 0 || (out.pitch[a] == out.pitch[b] && out.oct[a] == out.oct[b] && out.gate[a] == out.gate[b] && out.vel[a] == out.vel[b]));
        }
        if (same)
        {
            out.length = 16;
            for (size_t i = 16; i < 32; ++i) { out.on[i] = 0; out.pitch[i] = 0; out.oct[i] = 0; out.vel[i] = 100; out.gate[i] = 50; }
        }
    }
    out.ok = true;
    return out;
}

// ------------------------------------------------------------------ export
static long long lcmll (long long a, long long b) { return a / std::gcd (a, b) * b; }

juce::MidiFile render (const Pattern& source, double bpm, int* stepsWritten)
{
    Pattern pt = source;
    if (bpm <= 0) bpm = 120;
    // one full cycle: every track back at its start (or the Reset length), at most 128 steps
    long long cycle = 1;
    if (pt.P.resetsteps > 0) cycle = pt.P.resetsteps;
    else for (int l = 0; l < NL; ++l) cycle = std::min (128LL, lcmll (cycle, (long long) pt.laneLen (l) * std::max (1, pt.div[(size_t) l])));
    cycle = juce::jlimit (1LL, 128LL, cycle);
    if (stepsWritten != nullptr) *stepsWritten = (int) cycle;

    const double sr = 48000, spp = sr * 60.0 / bpm, stepSamples = RATE_TICKS[(size_t) pt.P.rate] / 480.0 * spp;
    const double total = cycle * stepSamples;
    Scheduler sc (pt); sc.prepare (sr);
    HostInfo h; h.playing = true; h.bpm = bpm; h.ppqValid = true;

    const int tpq = 960;
    auto ticks = [&] (double sample) { return std::round (sample / spp * tpq); };
    juce::MidiMessageSequence seq;
    seq.addEvent (juce::MidiMessage::textMetaEvent (3, "SEQ-P"), 0);
    seq.addEvent (juce::MidiMessage::tempoMetaEvent ((int) std::lround (60000000.0 / bpm)), 0);
    seq.addEvent (juce::MidiMessage::timeSignatureMetaEvent (4, 4), 0);
    std::map<int, int> sounding;
    const int block = 256;
    for (long long b = 0; b * block < (long long) (total + 4 * stepSamples); ++b)
    {
        h.ppq = (double) (b * block) / spp;
        std::vector<MidiOut> o; std::vector<MidiIn> in;
        if (b == 0) in.push_back ({ 0, 60, 100 });                 // hold C3
        sc.process (block, h, in, o);
        for (auto& e : o)
        {
            const double at = (double) (b * block + e.sample);
            if (e.cc)          { if (at < total) seq.addEvent (juce::MidiMessage::controllerEvent (1, e.note, e.vel), ticks (at)); }
            else if (e.vel > 0) { if (at < total) { seq.addEvent (juce::MidiMessage::noteOn (1, e.note, (juce::uint8) e.vel), ticks (at)); ++sounding[e.note]; } }
            else if (sounding[e.note] > 0)
            {
                seq.addEvent (juce::MidiMessage::noteOff (1, e.note), ticks (std::min (at, total)));   // cut at the loop end
                --sounding[e.note];
            }
        }
    }
    for (auto& [note, c] : sounding)
        for (int i = 0; i < c; ++i) seq.addEvent (juce::MidiMessage::noteOff (1, note), ticks (total));
    seq.addEvent (juce::MidiMessage::endOfTrack(), ticks (total));
    seq.sort();
    seq.updateMatchedPairs();

    juce::MidiFile midi;
    midi.setTicksPerQuarterNote (tpq);
    midi.addTrack (seq);
    return midi;
}

bool exportFile (const Pattern& pattern, double bpm, const juce::File& file, int* stepsWritten)
{
    auto midi = render (pattern, bpm, stepsWritten);
    file.deleteFile();
    juce::FileOutputStream out (file);
    if (! out.openedOk()) return false;
    return midi.writeTo (out, 1);
}
}
