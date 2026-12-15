#!/bin/bash
# Builds seqpigold.vst3 and installs it to ~/Library/Audio/Plug-Ins/VST3
# Needs: Xcode command line tools (xcode-select --install) and CMake (brew install cmake).
set -e
cd "$(dirname "$0")"
command -v cmake >/dev/null || { echo "CMake not found. Install it with:  brew install cmake"; exit 1; }
xcode-select -p >/dev/null 2>&1 || { echo "Xcode command line tools not found. Install them with:  xcode-select --install"; exit 1; }

echo "== Configuring (first run downloads JUCE, ~1 minute)"
cmake -B build -DCMAKE_BUILD_TYPE=Release
echo "== Testing the sequencer engine"
cmake --build build --target engine_tests -j 8 && ./build/engine_tests
echo "== Building the VST3"
cmake --build build --config Release --target SEQ_PIG_VST3 -j 8

echo
echo "Done. Installed: ~/Library/Audio/Plug-Ins/VST3/seqpigold.vst3"
echo "In Live: Preferences > Plug-Ins > 'Use VST3 Plug-In System Folders' on, then Rescan."
