// Plays every factory sound, checks presets and saved projects, and takes pictures of the panel.
#include "../Source/Processor.h"
#include "../Source/Editor.h"
#include <iostream>
using namespace juce;
static int failures = 0; static void check(bool ok, const String& what) { if (!ok) failures++; std::cout << (ok ? "ok    " : "FAIL  ") << what << std::endl; }
static AudioBuffer<float> play(Unit6Processor& p, std::vector<int> notes, double on, double off, int block = 256, double sr = 48000) {
    AudioBuffer<float> out(2, (int)((on+off)*sr)); int pos = 0, offAt = (int)(on*sr); bool started = false, stopped = false;
    while (pos < out.getNumSamples()) { const int n = jmin(block, out.getNumSamples()-pos); AudioBuffer<float> b(2, n); MidiBuffer m;
        if (!started) { for (int k : notes) m.addEvent(MidiMessage::noteOn(1, k, 1.f), 0); started = true; }
        if (!stopped && offAt < pos+n) { for (int k : notes) m.addEvent(MidiMessage::noteOff(1, k), jmax(0, offAt-pos)); stopped = true; }
        p.processBlock(b, m); for (int c=0;c<2;c++) out.copyFrom(c, pos, b, c, 0, n); pos += n; }
    return out; }
static void set(Unit6Processor& p, const char* id, float v) { auto* q = p.state.getParameter(id); q->setValueNotifyingHost(q->convertTo0to1(v)); }
static void picture(Component& c, const File& f, float scale) { auto i = c.createComponentSnapshot(c.getLocalBounds(), true, scale); f.deleteFile(); FileOutputStream s(f); PNGImageFormat().writeImageToStream(i, s); }
int main(int argc, char** argv) {
    ScopedJuceInitialiser_GUI gui; File dir = File::getCurrentWorkingDirectory().getChildFile(argc > 1 ? argv[1] : "test-out"); dir.createDirectory();
    auto data = dir.getChildFile("data"); data.deleteRecursively(); PresetManager::folderOverride() = data;
    { Unit6Processor p; p.setPlayConfigDetails(0, 2, 48000, 256); p.prepareToPlay(48000, 256); int n = 0;
      for (auto& s : p.presets.sounds()) { p.presets.load(n++); AudioBuffer<float> idle(2, 4800); MidiBuffer none; for (int i=0;i<15;i++) p.processBlock(idle, none);
          const bool one = (int)p.state.getRawParameterValue(ids::keyMode)->load() != 0; auto a = play(p, one ? std::vector<int> { 48 } : std::vector<int> { 48, 55, 60, 63 }, 2.5, 1.5);
          const float peak = a.getMagnitude(0, a.getNumSamples()), rms = a.getRMSLevel(0, 0, 120000); std::cout << String(n).paddedLeft(' ', 3) << " " << s.name.paddedRight(' ', 24) << " peak " << String(Decibels::gainToDecibels(peak), 1) << "  rms " << String(Decibels::gainToDecibels(rms), 1) << std::endl;
          if (peak < .01f || peak > .8f) check(false, s.name + " level");
          if (argc > 2) { WavAudioFormat w; auto f = dir.getChildFile(String(n).paddedLeft('0', 2) + ".wav"); f.deleteFile(); std::unique_ptr<AudioFormatWriter> wr(w.createWriterFor(new FileOutputStream(f), 48000, 1, 24, {}, 0)); wr->writeFromAudioSampleBuffer(a, 0, a.getNumSamples()); } }
      check(n == 32, "32 factory sounds"); }
    { Unit6Processor p; p.prepareToPlay(48000, 256); auto a = play(p, {}, .5, 2.5); check(a.getMagnitude(0, a.getNumSamples()) < 1e-6f, "silent without notes");
      play(p, { 60 }, .2, 8); auto b = play(p, { 60 }, .5, .1); check(b.getMagnitude(0, 24000) > .02f, "wakes up after a long silence"); }
    { auto render = [](int block) { Unit6Processor p; p.prepareToPlay(48000, block); p.presets.load(0); return play(p, { 45, 52, 60 }, 1, .5, block); }; auto a = render(64), b = render(512); float d = 0; for (int i=0;i<a.getNumSamples();i++) d = jmax(d, std::abs(a.getSample(0, i)-b.getSample(0, i))); check(d < .02f, "same sound with 64 and 512 sample buffers, difference " + String(d, 5)); }
    { Unit6Processor p; p.prepareToPlay(48000, 256); auto& ps = p.presets; ps.load(ps.find("Acid Tide", false)); set(p, ids::cutoff, 7.25f); set(p, ids::arpMode, 2); check(ps.edited(), "moving a control marks the sound as edited");
      check(ps.overwrite().failed(), "factory sounds are protected"); check(ps.saveAs("My Bass").wasOk() && ps.isUser() && ps.name() == "My Bass" && !ps.edited(), "save as new"); check(ps.saveAs("my bass").failed(), "no two sounds with one name");
      ps.toggleFavourite(ps.index()); check(ps.rename("Other: Bass/1").wasOk() && ps.favourite(ps.index()), "rename keeps favourite: " + ps.name()); check(ps.rename(ps.name().toUpperCase()).wasOk(), "rename changing only capitals");
      const int mine = ps.index(); set(p, ids::cutoff, 3.5f); check(ps.overwrite().wasOk(), "replace"); ps.load(0); ps.load(mine); check(std::abs(p.state.getRawParameterValue(ids::cutoff)->load()-3.5f) < .01f, "loads what was saved");
      set(p, ids::volume, 4); ps.load(3); check(std::abs(p.state.getRawParameterValue(ids::volume)->load()-4) < .01f, "volume is not changed by sounds");
      ps.load(mine); set(p, ids::resonance, 9); p.setChordText("0 4 7 - - -"); MemoryBlock m; p.getStateInformation(m); Unit6Processor q; q.setStateInformation(m.getData(), (int)m.getSize());
      bool same = true; for (int i=0;i<p.getParameters().size();i++) same &= std::abs(p.getParameters()[i]->getValue()-q.getParameters()[i]->getValue()) < 1e-3f; check(same && q.presets.name() == ps.name() && q.presets.edited() && q.chordText() == "0 4 7 - - -", "project recall");
      Unit6Processor r; check(r.presets.find(ps.name(), true) >= 0, "user sounds seen by a second instance"); check(ps.remove(mine) && ps.find("OTHER BASS1", true) < 0, "delete"); }
    { Unit6Processor p; p.prepareToPlay(48000, 256); p.presets.load(p.presets.find("Init", false)); AudioBuffer<float> b(2, 256); MidiBuffer m; for (int k : { 48, 51, 55 }) m.addEvent(MidiMessage::noteOn(1, k, 1.f), 0); p.processBlock(b, m); m.clear(); for (int i=0;i<20;i++) p.processBlock(b, m); set(p, ids::keyMode, 2); for (int i=0;i<20;i++) p.processBlock(b, m);
      check(p.chordText().contains("3") && p.chordText().contains("7"), "chord memory learns the held keys: " + p.chordText()); }
    { Unit6Processor p; p.prepareToPlay(48000, 256); p.presets.load(p.presets.find("Init", false)); set(p, ids::hold, 1); play(p, { 60 }, .2, .5); auto a = play(p, {}, .1, .5); check(a.getMagnitude(0, 1000) > .02f, "hold keeps the note"); set(p, ids::hold, 0); play(p, {}, .1, 1); auto c = play(p, {}, .1, .5); check(c.getMagnitude(0, 1000) < 1e-3f, "hold off stops it"); }
    { Unit6Processor p; p.prepareToPlay(48000, 512); const char* n[] = { "Deep Current", "Six Voice Unison", "Init" }; for (auto* s : n) { p.presets.load(p.presets.find(s, false)); auto t = Time::getMillisecondCounterHiRes(); play(p, { 45, 48, 52, 57, 60, 64 }, 4.9, .1, 512); std::cout << "      processor load " << s << ": " << String((Time::getMillisecondCounterHiRes()-t)/50, 1) << " %" << std::endl; } play(p, {}, 1, 3); auto t = Time::getMillisecondCounterHiRes(); play(p, {}, 5, 0, 512); std::cout << "      silent: " << String((Time::getMillisecondCounterHiRes()-t)/50, 2) << " %" << std::endl; }
    { Unit6Processor p; p.prepareToPlay(48000, 256); std::unique_ptr<AudioProcessorEditor> e(p.createEditor()); auto* u = dynamic_cast<Unit6Editor*>(e.get()); auto& d = u->display(); e->setSize(1774, 887);
      auto shot = [&](const char* n, float s) { picture(*e, dir.getChildFile(String(n) + ".png"), s); }; shot("main", 2); picture(d, dir.getChildFile("lcd1.png"), 2);
      auto click = [&](Component& c, float x, float y) { auto src = Desktop::getInstance().getMainMouseSource(); const auto t = Time::getCurrentTime(); MouseEvent ev(src, { x, y }, ModifierKeys::leftButtonModifier, 1, 0, 0, 0, 0, &c, &c, t, { x, y }, t, 1, false); c.mouseDown(ev); c.mouseUp(ev); };
      click(d, 430, 88); check(p.presets.index() == 1, "arrow on the display"); click(d, 70, 160); check(d.page == Lcd::Page::Browse, "browse"); click(d, 200, 40+27*3+10); check(p.presets.index() == 3, "sound chosen in the list: " + p.presets.name()); click(d, 28, 50); check(p.presets.favourite(0), "star"); click(d, 28, 50); click(d, 410, 15); click(d, 380, 160); check(d.page == Lcd::Page::Main, "factory sounds cannot be renamed");
      click(d, 227, 160); check(d.page == Lcd::Page::NameNew, "save asks for a name"); d.entry.setText("Clicked"); click(d, 100, 160); check(p.presets.isUser() && p.presets.name() == "Clicked", "save by clicking"); click(d, 380, 160); check(d.page == Lcd::Page::NameChange, "rename"); click(d, 350, 160); p.presets.remove(p.presets.index()); p.presets.load(0); d.message("");
      for (auto* c : u->panelView().getChildren()) { if (c->getTitle() == "Unison") { click(*c, 27, 47); check(p.state.getRawParameterValue(ids::keyMode)->load() == 1.f, "UNISON button"); } if (c->getTitle() == "MG Mod") { click(*c, 15, 40); check(p.state.getRawParameterValue(ids::mgDest)->load() == 1.f, "MOD switch"); } if (c->getTitle() == "Arp Latch") { click(*c, 15, 15); check(p.state.getRawParameterValue(ids::arpLatch)->load() == 1.f, "LATCH switch"); } if (c->getTitle() == "Waveform") { click(*c, 46, 46); check(p.state.getRawParameterValue(ids::wave)->load() == 1.f, "WAVEFORM knob"); } }
      p.presets.load(0);
      d.showValue("Cutoff", "6.35"); picture(d, dir.getChildFile("lcd2.png"), 2); d.go(Lcd::Page::Browse); picture(d, dir.getChildFile("lcd3.png"), 2); p.presets.toggleFavourite(2); p.presets.saveAs("Tuesday Bass"); d.go(Lcd::Page::Main); picture(d, dir.getChildFile("lcd4.png"), 2); d.tab = Lcd::Tab::User; d.go(Lcd::Page::Browse); picture(d, dir.getChildFile("lcd5.png"), 2); d.go(Lcd::Page::NameNew); picture(d, dir.getChildFile("lcd6.png"), 2); d.go(Lcd::Page::SaveMenu); picture(d, dir.getChildFile("lcd7.png"), 2); d.go(Lcd::Page::Main); d.message("SAVED"); picture(d, dir.getChildFile("lcd8.png"), 2);
      u->openAbout(true); shot("about", 1); u->openAbout(false); e->setSize(1000, 500); shot("small", 1); }
    std::cout << (failures ? String(failures) + " FAILED" : String("ALL OK")) << std::endl; return failures;
}
