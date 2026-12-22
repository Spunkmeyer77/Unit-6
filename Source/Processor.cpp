#include "Processor.h"
#include "Editor.h"
#include <cstring>
using namespace juce;
using APVTS = AudioProcessorValueTreeState;

static constexpr int CHUNK = 16;   // samples between control updates

APVTS::ParameterLayout Unit6Processor::layout() {
    APVTS::ParameterLayout l;
    auto knob = [&](const char* id, const char* name, float lo, float hi, float def, float step, std::function<String(float)> text, std::function<float(const String&)> back = {}) {
        if (!back) back = [](const String& s) { return s.getFloatValue(); };
        l.add(std::make_unique<AudioParameterFloat>(ParameterID { id, 1 }, name, NormalisableRange<float>(lo, hi, step), def,
            AudioParameterFloatAttributes().withStringFromValueFunction([text](float v, int) { return text(v); }).withValueFromStringFunction(back))); };
    auto pick = [&](const char* id, const char* name, StringArray c, int def) { l.add(std::make_unique<AudioParameterChoice>(ParameterID { id, 1 }, name, c, def)); };
    auto flag = [&](const char* id, const char* name) { l.add(std::make_unique<AudioParameterBool>(ParameterID { id, 1 }, name, false, AudioParameterBoolAttributes().withStringFromValueFunction([](bool b, int) { return b ? "ON" : "OFF"; }))); };
    auto num = [](float v) { return String(v, 2); };
    auto plus = [](float v, int d) { return (v > 0 ? "+" : "") + String(v, d); };

    knob(ids::volume, "Volume", 0, 10, 7, .01f, num);
    knob(ids::tune, "Tune", 0, 10, 5, .01f, [plus](float v) { return plus((v-5)*10, 1) + " CENTS"; }, [](const String& s) { return s.getFloatValue()/10+5; });
    pick(ids::octave, "Octave", { "16'", "8'", "4'" }, 1);
    pick(ids::wave, "Waveform", { "SAW", "PULSE", "PWM" }, 0);
    knob(ids::pw, "PW/PWM", 0, 10, 0, .01f, num);
    knob(ids::pwmSpeed, "PWM Speed", 0, 10, 3, .01f, num);
    pick(ids::sub, "Sub Osc", { "OFF", "1 OCT DOWN", "2 OCT DOWN" }, 0);
    knob(ids::cutoff, "Cutoff", 0, 10, 6, .01f, num);
    knob(ids::resonance, "Resonance", 0, 10, 2, .01f, num);
    knob(ids::egInt, "EG Intensity", -5, 5, 1, .01f, [plus](float v) { return plus(v, 2); });
    knob(ids::kbdTrack, "KBD Track", 0, 10, 5, .01f, num);
    pick(ids::vcaMode, "VCA Mode", { "EG", "GATE" }, 0);
    knob(ids::attenuator, "Attenuator", -10, 10, 0, .1f, [plus](float v) { return plus(v, 1) + " dB"; });
    knob(ids::bendRange, "Bend Intensity", 0, 12, 2, .5f, [](float v) { return String(v, 1) + " SEMITONES"; });
    knob(ids::mgFreq, "MG Frequency", 0, 10, 5.4f, .01f, num);
    knob(ids::mgDelay, "MG Delay", 0, 10, 0, .01f, num);
    knob(ids::mgLevel, "MG Level", 0, 10, 0, .01f, num);
    pick(ids::mgDest, "MG Mod", { "VCO", "VCF", "VCA" }, 0);
    knob(ids::attack, "Attack", 0, 10, 0, .01f, num);
    knob(ids::decay, "Decay", 0, 10, 7, .01f, num);
    knob(ids::sustain, "Sustain", 0, 10, 7, .01f, num);
    knob(ids::release, "Release", 0, 10, 5, .01f, num);
    pick(ids::effect, "Effects Mode", { "OFF", "CHORUS", "PHASE", "ENSEMBLE" }, 0);
    knob(ids::effectSpeed, "Effects Speed/Intensity", 0, 10, 5, .01f, num);
    pick(ids::keyMode, "Key Assign Mode", { "POLY", "UNISON", "CHORD MEMORY" }, 0);
    flag(ids::hold, "Hold");
    flag(ids::arp, "Arpeggio");
    knob(ids::arpSpeed, "Arp Speed", 0, 10, 6, .01f, [this](float v) { return syncOn ? String(stepAt(v).name) : String(.4*std::pow(100., v/10), 1) + " Hz"; }, [](const String& s) { if (s.containsChar('/')) for (int i=0;i<=10;i++) if (s.trim().equalsIgnoreCase(stepAt(i).name)) return (float)i; return (float)(5*std::log10(jmax(.4f, s.getFloatValue())/.4)); });
    pick(ids::arpRange, "Arp Range", { "1 OCT", "2 OCT", "FULL" }, 0);
    pick(ids::arpMode, "Arp Mode", { "UP", "DOWN", "UP/DOWN" }, 0);
    flag(ids::arpLatch, "Arp Latch");
    l.add(std::make_unique<AudioParameterBool>(ParameterID { ids::arpSync, 1 }, "Arp Sync", true, AudioParameterBoolAttributes().withStringFromValueFunction([](bool b, int) { return b ? "DAW TEMPO" : "FREE"; })));
    return l;
}

namespace { enum P { Vol, Tune, Oct, Wave, Pw, PwmS, Sub, Cut, Res, EgI, Kbd, VcaM, Att, BendR, MgF, MgD, MgL, MgT, A, D, S, R, Fx, FxS, KeyM, Hold, Arp, ArpS, ArpR, ArpM, ArpL, ArpY, Count };
const char* const order[] = { ids::volume, ids::tune, ids::octave, ids::wave, ids::pw, ids::pwmSpeed, ids::sub, ids::cutoff, ids::resonance, ids::egInt, ids::kbdTrack, ids::vcaMode, ids::attenuator, ids::bendRange,
    ids::mgFreq, ids::mgDelay, ids::mgLevel, ids::mgDest, ids::attack, ids::decay, ids::sustain, ids::release, ids::effect, ids::effectSpeed, ids::keyMode, ids::hold, ids::arp, ids::arpSpeed, ids::arpRange, ids::arpMode, ids::arpLatch, ids::arpSync };
juce::uint64 pack(const unit6::KeyAssigner::ChordShape& c) { juce::uint64 b = c.mask; for (int i=0;i<6;i++) b |= (juce::uint64)(c.offset[i]&127) << (6+7*i); return b; }
unit6::KeyAssigner::ChordShape unpack(juce::uint64 b) { unit6::KeyAssigner::ChordShape c {}; c.mask = (uint8_t)(b&63); for (int i=0;i<6;i++) c.offset[i] = (int)(b >> (6+7*i) & 127); return c; } }

Unit6Processor::Unit6Processor()
    : AudioProcessor(BusesProperties().withOutput("Output", AudioChannelSet::stereo(), true)), state(*this, nullptr, "UNIT6", layout()), presets(*this) {
    static_assert(Count == 32 && numElementsInArray(order) == 32);
    for (int i=0;i<Count;i++) raw.v[i] = state.getRawParameterValue(order[i]);
    chordBits = 63;
    presets.start();
}
bool Unit6Processor::isBusesLayoutSupported(const BusesLayout& b) const { auto o = b.getMainOutputChannelSet(); return o == AudioChannelSet::stereo() || o == AudioChannelSet::mono(); }

void Unit6Processor::prepareToPlay(double sampleRate, int) {
    rate = sampleRate; engine.allOff(); held.reset(); sustained.reset(); pedal = false; restingFor = 0; started = true;
    readControls(true); engine.prepare(sampleRate); setLatencySamples(engine.latency());
    chordChanged = true;
}

String Unit6Processor::chordText() const { auto c = unpack(chordBits); StringArray a; for (int i=0;i<6;i++) a.add((c.mask>>i&1) ? String(c.offset[i]) : String("-")); return a.joinIntoString(" "); }
void Unit6Processor::setChordText(const String& t) {
    auto a = StringArray::fromTokens(t, " ", ""); unit6::KeyAssigner::ChordShape c {}; 
    for (int i=0;i<6 && i<a.size();i++) if (a[i] != "-") { c.offset[i] = jlimit(0, 127, a[i].getIntValue()); c.mask |= (uint8_t)(1<<i); }
    if (!c.mask) c.mask = 63;
    chordBits = pack(c); chordChanged = true;
}

// CUTOFF is printed to the factory calibration: about 14 Hz at 0, 523 Hz at 5, 19 kHz at 10.
// The engine's own scale comes from one measured unit: 208 Hz at 5 and 1.98 octaves per number.
static double cutoffFromPanel(double knob) { return 5+(std::log2(523/208.)+1.04*(knob-5))/1.98; }

void Unit6Processor::readControls(bool jump) {
    auto g = [this](P i) { return (double)raw.v[i]->load(std::memory_order_relaxed); };
    const double k = jump ? 1 : 1-std::exp(-CHUNK/(rate*.006)); auto& p = engine.p;
    auto to = [k](double& v, double t) { v += (t-v)*k; if (std::abs(t-v) < 1e-6) v = t; };
    p.octave = (int)g(Oct); p.wave = (int)g(Wave); p.sub = (int)g(Sub); p.vcaGate = g(VcaM) > .5; p.mgDest = (int)g(MgT); p.effect = (int)g(Fx);
    to(p.pw, g(Pw)); to(p.pwmSpeed, g(PwmS)); to(p.cutoff, cutoffFromPanel(g(Cut))); to(p.resonance, g(Res)); to(p.egInt, g(EgI)*2); to(p.kbdTrack, g(Kbd));
    to(p.mgFreq, g(MgF)); to(p.mgDelay, g(MgD)); to(p.mgLevel, g(MgL)); to(p.mgWheel, mgWheel.load()*10); to(p.sustain, g(S)); to(p.effectSpeed, g(FxS));
    p.attack = g(A); p.decay = g(D); p.release = g(R); p.volume = std::pow(10., g(Att)/20);
    to(p.tuneCents, (g(Tune)-5)*10); to(engine.pitchBendCents, bendWheel.load()*g(BendR)*100);
    p.arpDir = (int)g(ArpM); p.arpRange = (int)g(ArpR); p.arpLatch = g(ArpL) > .5; syncOn = g(ArpY) > .5;
    const bool sync = syncOn && hostTempo; const double beats = stepAt(g(ArpS)).beats; p.hostClock = sync && hostRuns; p.arpHz = sync ? bpm/60/beats : .4*std::pow(100., g(ArpS)/10);
    if (beats != stepBeats) { stepBeats = beats; stepIndex = (int64)std::floor(ppq/beats+1e-6); }

    // The buttons of the key assigner follow the parameters, one press at a time.
    using K = unit6::KeyAssigner; auto& keys = engine.keys; const auto want = (K::Mode)(int)g(KeyM); const bool wantArp = g(Arp) > .5, wantHold = g(Hold) > .5;
    if (keys.mode() == K::Chord && !wasChord && !chordChanged) chordBits = pack(keys.chordShape());   // a chord was just memorised
    wasChord = keys.mode() == K::Chord;
    if (keys.mode() != want) keys.press(want);
    else {
        if (chordChanged.exchange(false)) keys.setChordShape(unpack(chordBits));
        if (keys.arpOn() != wantArp) keys.pressArp(); else if (!wantArp && keys.holdOn() != wantHold) keys.pressHold();
    }
}

void Unit6Processor::midi(const MidiMessage& m) {
    keyboard.processNextMidiEvent(m);
    if (m.isNoteOn()) { int n = m.getNoteNumber(); held[(size_t)n] = true; sustained[(size_t)n] = false; engine.noteOff(n); engine.noteOn(n); }
    else if (m.isNoteOff()) { auto n = (size_t)m.getNoteNumber(); held[n] = false; if (pedal) sustained[n] = true; else engine.noteOff((int)n); }
    else if (m.isPitchWheel()) bendWheel = jlimit(-1.f, 1.f, (float)(m.getPitchWheelValue()-8192)/8191.f);
    else if (m.isController() && m.getControllerNumber() == 1) mgWheel = (float)m.getControllerValue()/127.f;
    else if (m.isController() && m.getControllerNumber() == 64) {
        pedal = m.getControllerValue() >= 64;
        if (!pedal) { for (size_t i=0;i<128;i++) if (sustained[i] && !held[i]) engine.noteOff((int)i); sustained.reset(); }
    }
    else if (m.isAllNotesOff() || m.isAllSoundOff()) { engine.allOff(); held.reset(); sustained.reset(); }
}

const Unit6Processor::Step& Unit6Processor::stepAt(double knob) {
    static const Step s[] = { { "1/1", 4 }, { "1/2", 2 }, { "1/4D", 1.5 }, { "1/4", 1 }, { "1/8D", .75 }, { "1/4T", 2/3. }, { "1/8", .5 }, { "1/8T", 1/3. }, { "1/16", .25 }, { "1/16T", 1/6. }, { "1/32", .125 } };
    return s[jlimit(0, 10, roundToInt(knob))];
}
void Unit6Processor::readHost() {
    hostTempo = hostRuns = false;
    if (auto* h = getPlayHead()) if (auto at = h->getPosition()) {
        if (auto b = at->getBpm(); b && *b > 1) { bpm = *b; hostTempo = true; }
        if (auto q = at->getPpqPosition(); q && hostTempo && at->getIsPlaying()) { hostRuns = true; ppq = *q;
            const double sample = bpm/60/rate; if (std::abs(ppq-nextPpq) > 4*sample+1e-4 && stepBeats > 0) stepIndex = (int64)std::floor((ppq-sample)/stepBeats+1e-6); }   // started or jumped: a step exactly here still counts
    }
    if (!hostRuns) nextPpq = -1e9;
}
void Unit6Processor::render(float* out, int n) {
    for (int pos = 0; pos < n;) {
        const int len = jmin(CHUNK, n-pos); readControls(false);
        const float v = *raw.v[Vol]/7.f, target = .3f*v*v; const float k = 1-std::exp(-1.f/(float)(rate*.01));
        for (int i=0;i<len;i++) {
            float y = 0;
            if (engine.p.hostClock) { const auto now = (int64)std::floor(ppq/stepBeats+1e-6); if (now != stepIndex) { stepIndex = now; engine.pulse(stepBeats*60/bpm); } }
            ppq += bpm/60/rate;
            if (restingFor > rate) { if (engine.idle()) restingFor = 0; }
            else { y = (float)engine.tick(); restingFor = engine.resting() ? restingFor+1 : 0; }
            outGain += (target-outGain)*k; out[pos+i] = y*outGain;
        }
        pos += len;
    }
}

void Unit6Processor::processBlock(AudioBuffer<float>& buffer, MidiBuffer& events) {
    ScopedNoDenormals fast; const int n = buffer.getNumSamples(); if (!started || buffer.getNumChannels() == 0) { buffer.clear(); return; }
    if (panic.exchange(false)) { engine.allOff(); held.reset(); sustained.reset(); pedal = false; }
    readHost();
    keyboard.processNextMidiBuffer(events, 0, n, true);
    auto* out = buffer.getWritePointer(0); int pos = 0;
    for (const auto e : events) { int at = jlimit(pos, n, e.samplePosition); render(out+pos, at-pos); pos = at; midi(e.getMessage()); }
    render(out+pos, n-pos);
    if (hostRuns) nextPpq = ppq;
    bool ok = true; for (int i=0;i<n;i++) { uint32 bits; std::memcpy(&bits, out+i, 4); ok &= (bits&0x7f800000u) != 0x7f800000u; }   // works with fast maths too
    if (!ok) { buffer.clear(); engine.prepare(rate); }
    for (int c=1;c<buffer.getNumChannels();c++) buffer.copyFrom(c, 0, buffer, 0, 0, n);
}

void Unit6Processor::getStateInformation(MemoryBlock& out) {
    auto xml = std::make_unique<XmlElement>("UNIT6STATE"); xml->setAttribute("version", 1); xml->setAttribute("scale", editorScale.load());
    presets.writeSelection(*xml); xml->addChildElement(presets.capture(true).release()); copyXmlToBinary(*xml, out);
}
void Unit6Processor::setStateInformation(const void* data, int size) {
    if (auto xml = getXmlFromBinary(data, size)) if (xml->hasTagName("UNIT6STATE")) {
        editorScale = (float)xml->getDoubleAttribute("scale", 0);
        if (auto* s = xml->getChildByName("SOUND")) presets.apply(*s, true);
        presets.readSelection(*xml);
    }
}
AudioProcessorEditor* Unit6Processor::createEditor() { return new Unit6Editor(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Unit6Processor(); }
