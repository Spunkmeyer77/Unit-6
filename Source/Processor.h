#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Engine/SynthEngine.h"
#include "Presets.h"

namespace ids {
#define ID(x) inline constexpr const char* x = #x;
ID(volume) ID(tune) ID(octave) ID(wave) ID(pw) ID(pwmSpeed) ID(sub) ID(cutoff) ID(resonance) ID(egInt) ID(kbdTrack)
ID(vcaMode) ID(attenuator) ID(bendRange) ID(mgFreq) ID(mgDelay) ID(mgLevel) ID(mgDest) ID(attack) ID(decay) ID(sustain) ID(release)
ID(effect) ID(effectSpeed) ID(keyMode) ID(hold) ID(arp) ID(arpSpeed) ID(arpRange) ID(arpMode) ID(arpLatch) ID(arpSync)
#undef ID
}

class Unit6Processor : public juce::AudioProcessor {
public:
    Unit6Processor();
    void prepareToPlay(double sampleRate, int blockSize) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void reset() override { panic = true; }
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "UNIT 6"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return presets.name(); }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    // Notes of CHORD MEMORY, packed so both threads can use them: six 7-bit offsets and a 6-bit voice mask.
    juce::String chordText() const;
    void setChordText(const juce::String&);

    // Arpeggiator speeds in step with the DAW, one for each number round the SPEED knob.
    struct Step { const char* name; double beats; };
    static const Step& stepAt(double knob);
    std::atomic<bool> syncOn { true };                   // kept beside the parameters so their texts can use it
    juce::AudioProcessorValueTreeState state;
    PresetManager presets;
    juce::MidiKeyboardState keyboard;
    std::atomic<float> bendWheel { 0 }, mgWheel { 0 };   // -1..1 and 0..1, moved by MIDI or on the panel
    std::atomic<float> editorScale { 0 };                // 0: not set yet

private:
    juce::AudioProcessorValueTreeState::ParameterLayout layout();
    void readHost();
    float get(const char* id) const { return state.getRawParameterValue(id)->load(); }
    void midi(const juce::MidiMessage&);
    void readControls(bool jump);
    void render(float* out, int n);

    unit6::Engine engine;
    double rate = 0; float outGain = 1; int restingFor = 0; bool started = false;
    bool pedal = false; std::bitset<128> held, sustained;
    std::atomic<bool> panic { false }, chordChanged { false };
    std::atomic<juce::uint64> chordBits { 0 };
    bool wasChord = false;
    bool hostTempo = false, hostRuns = false; double bpm = 120, ppq = 0, nextPpq = -1e9, stepBeats = 0; juce::int64 stepIndex = 0;
    struct Raw { std::atomic<float>* v[32]; } raw;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Unit6Processor)
};
