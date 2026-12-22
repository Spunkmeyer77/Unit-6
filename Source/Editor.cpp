#include "Editor.h"
#include "BinaryData.h"
using namespace juce;

// ---------------------------------------------------------------- pictures
static Image shrink(const Image& src, int w, int h) {   // area average on premultiplied pixels
    if (src.getWidth() <= w || src.getHeight() <= h) return src.rescaled(w, h, Graphics::highResamplingQuality);
    Image in = src.convertedToFormat(Image::ARGB), out(Image::ARGB, w, h, true); Image::BitmapData a(in, Image::BitmapData::readOnly), b(out, Image::BitmapData::writeOnly);
    const int sw = in.getWidth(), sh = in.getHeight(); std::vector<float> mid((size_t)(w*sh*4));
    auto weights = [](int n, int m) { std::vector<std::vector<std::pair<int,float>>> r((size_t)m); const double k = (double)n/m; for (int i=0;i<m;i++) { double s = i*k, e = s+k; for (int j=(int)s;j<n && j<e;j++) { double c = jmin(e, j+1.)-jmax(s, (double)j); if (c > 1e-6) r[(size_t)i].push_back({ j, (float)(c/k) }); } } return r; };
    auto wx = weights(sw, w), wy = weights(sh, h);
    for (int y=0;y<sh;y++) { auto* line = a.getLinePointer(y); for (int x=0;x<w;x++) for (int c=0;c<4;c++) { float s = 0; for (auto& p : wx[(size_t)x]) s += p.second*line[p.first*a.pixelStride+c]; mid[(size_t)((y*w+x)*4+c)] = s; } }
    for (int y=0;y<h;y++) { auto* line = b.getLinePointer(y); for (int x=0;x<w;x++) for (int c=0;c<4;c++) { float s = 0; for (auto& p : wy[(size_t)y]) s += p.second*mid[(size_t)((p.first*w+x)*4+c)]; line[x*b.pixelStride+c] = (uint8)jlimit(0, 255, roundToInt(s)); } }
    return out;
}
void Art::draw(Graphics& g, Rectangle<float> r, float angle) const {
    if (full.isNull()) return; const float k = g.getInternalContext().getPhysicalPixelScaleFactor(); const int w = jmax(1, roundToInt(r.getWidth()*k)), h = jmax(1, roundToInt(r.getHeight()*k));
    if (fitted.getWidth() != w || fitted.getHeight() != h) fitted = shrink(full, w, h);
    auto t = AffineTransform::scale(r.getWidth()/(float)w, r.getHeight()/(float)h).translated(r.getX(), r.getY()); if (angle != 0) t = t.rotated(angle, r.getCentreX(), r.getCentreY());
    g.setImageResamplingQuality(angle != 0 ? Graphics::highResamplingQuality : Graphics::mediumResamplingQuality); g.drawImageTransformed(fitted, t);
}
Artwork::Artwork() {
    auto load = [](const char* n) { int size = 0; for (int i=0;i<BinaryData::namedResourceListSize;i++) if (String(BinaryData::namedResourceList[i]) == n) { auto* d = BinaryData::getNamedResource(n, size); return ImageFileFormat::loadFrom(d, (size_t)size).convertedToFormat(Image::ARGB); } jassertfalse; return Image(); };
    panel = Art(load("Panel_png")); cap = Art(load("Knob_Cap_png")); skirt = Art(load("Knob_Skirt_png")); name = Art(load("Name_png"));
    sw[0] = Art(load("Switch_Up_png")); sw[1] = Art(load("Switch_Middle_png")); sw[2] = Art(load("Switch_Down_png"));
    const char* c[] = { "Orange", "Cream", "Tan" }; for (int i=0;i<3;i++) { button[i][0] = Art(load((String(c[i]) + "_Off_png").toRawUTF8())); button[i][1] = Art(load((String(c[i]) + "_On_png").toRawUTF8())); }
    auto strip = load("Wheels_png"); const int w = strip.getWidth()/33; for (int i=0;i<33;i++) wheel[i] = Art(strip.getClippedImage({ i*w, 0, w, strip.getHeight() }).createCopy());
    logo = Art(load("Logo_png"));
}

// ---------------------------------------------------------------- controls
namespace {
String valueOf(RangedAudioParameter& p) { return p.getText(p.getValue(), 64); }

struct Knob : Slider {
    Knob(Unit6Processor& pr, const Artwork& a, Lcd& l, const char* id, std::vector<float> stops = {}) : proc(pr), arpSpeed(String(id) == ids::arpSpeed), art(a), lcd(l), param(*pr.state.getParameter(id)), angles(std::move(stops)) {
        setSliderStyle(RotaryVerticalDrag); setTextBoxStyle(NoTextBox, true, 0, 0); setMouseDragSensitivity(angles.empty() ? 260 : 120); setTitle(param.getName(64)); setPopupMenuEnabled(false);
        att = std::make_unique<SliderParameterAttachment>(param, *this); setDoubleClickReturnValue(true, param.convertFrom0to1(param.getDefaultValue()));
    }
    float angle() { if (!angles.empty()) return angles[(size_t)jlimit(0, (int)angles.size()-1, roundToInt(getValue()))]; return -150+300*(float)valueToProportionOfLength(arpSpeed && proc.syncOn ? std::round(getValue()) : getValue()); }
    void paint(Graphics& g) override { auto r = getLocalBounds().toFloat(); art.skirt.draw(g, r); art.cap.draw(g, r, degreesToRadians(angle())); }
    bool hitTest(int x, int y) override { auto c = getLocalBounds().getCentre(); return Point<int>(x, y).getDistanceFrom(c) <= getWidth()/2; }
    void startedDragging() override { say(); }
    void mouseDown(const MouseEvent& e) override {
        if (!e.mods.isPopupMenu()) { Slider::mouseDown(e); return; }
        if (!arpSpeed) return;
        PopupMenu m; const bool on = proc.syncOn; m.addSectionHeader("ARPEGGIATOR SPEED"); m.addItem(1, "Synced to DAW tempo", true, on); m.addItem(2, "Free speed", true, !on);
        m.showMenuAsync(PopupMenu::Options().withTargetComponent(this), [s = SafePointer<Knob>(this)](int r) { if (s && r) s->setSync(r == 1); });
    }
    void mouseDrag(const MouseEvent& e) override { if (!e.mods.isPopupMenu()) Slider::mouseDrag(e); }
    void setSync(bool b) { auto* q = proc.state.getParameter(ids::arpSync); q->beginChangeGesture(); q->setValueNotifyingHost(b ? 1.f : 0.f); q->endChangeGesture(); proc.syncOn = b; repaint(); lcd.showValue("Arp Speed", q->getText(b ? 1.f : 0.f, 64)); }
    void valueChanged() override { if (isMouseOverOrDragging()) say(); }
    void mouseWheelMove(const MouseEvent& e, const MouseWheelDetails& d) override {
        if (angles.empty()) { Slider::mouseWheelMove(e, d); return; }
        const auto now = Time::getMillisecondCounter(); if (d.deltaY != 0 && now-lastStep > 120) { lastStep = now; setValue(getValue()+(d.deltaY > 0 ? 1 : -1), sendNotificationSync); } }
    void mouseUp(const MouseEvent& e) override { if (e.mods.isPopupMenu()) return;   // stepped knobs: a click on a label side moves one step
        const bool click = !e.mouseWasDraggedSinceMouseDown(); Slider::mouseUp(e); if (click && !angles.empty() && e.getNumberOfClicks() == 1) setValue(getValue() >= getMaximum() ? getMinimum() : getValue()+1, sendNotificationSync); }
    void say() { lcd.showValue(param.getName(64), param.getText(param.convertTo0to1((float)getValue()), 64)); }
    Unit6Processor& proc; const bool arpSpeed; const Artwork& art; Lcd& lcd; RangedAudioParameter& param; std::vector<float> angles; std::unique_ptr<SliderParameterAttachment> att; uint32 lastStep = 0;
};

// Slide switch. The printed words beside it can be clicked too.
struct Switch : Component {
    Switch(Unit6Processor& pr, const Artwork& a, Lcd& l, const char* id, Rectangle<float> s, int n, bool lowOnTop) : art(a), lcd(l), param(*pr.state.getParameter(id)), slot(s), steps(n), flip(!lowOnTop),
        att(param, [this](float v) { value = roundToInt(v); repaint(); }) { setTitle(param.getName(64)); att.sendInitialUpdate(); }
    void paint(Graphics& g) override { const int pos = flip ? steps-1-value : value; art.sw[steps == 2 ? (pos ? 2 : 0) : jlimit(0, 2, pos)].draw(g, slot); }
    void mouseDown(const MouseEvent& e) override { att.beginGesture(); drag(e); lcd.showValue(param.getName(64), valueOf(param)); }
    void mouseDrag(const MouseEvent& e) override { drag(e); }
    void mouseUp(const MouseEvent&) override { att.endGesture(); }
    void drag(const MouseEvent& e) { const int pos = jlimit(0, steps-1, (int)((e.position.y-slot.getY()-slot.getHeight()*.08f)/(slot.getHeight()*.84f)*(float)steps)), v = flip ? steps-1-pos : pos; if (v != value) { att.setValueAsPartOfGesture((float)v); lcd.showValue(param.getName(64), valueOf(param)); } }
    const Artwork& art; Lcd& lcd; RangedAudioParameter& param; Rectangle<float> slot; int steps; bool flip; int value = 0; ParameterAttachment att;
};

struct Key : Component {
    Key(const Artwork& a, int c, String title) : art(a), colour(c) { setTitle(title); }
    void paint(Graphics& g) override { auto r = getLocalBounds().toFloat(); art.button[colour][lit ? 1 : 0].draw(g, r); if (down) { g.setColour(Colours::black.withAlpha(.16f)); g.fillRoundedRectangle(r.reduced(6.5f, 7.f), 2.5f); } }
    void mouseDown(const MouseEvent&) override { down = true; repaint(); if (press) press(); }
    void mouseUp(const MouseEvent&) override { down = false; repaint(); }
    void light(bool b) { if (b != lit) { lit = b; repaint(); } }
    const Artwork& art; int colour; bool lit = false, down = false; std::function<void()> press;
};

struct Wheel : Component {
    Wheel(const Artwork& a, Lcd& l, std::atomic<float>& v, bool springs) : art(a), lcd(l), value(v), bend(springs) { setTitle(bend ? "Bend" : "MG"); }
    void paint(Graphics& g) override { shown = value.load(); const float p = bend ? -shown : 1-2*shown; art.wheel[jlimit(0, 32, roundToInt(16+16*p))].draw(g, getLocalBounds().toFloat()); }
    void mouseDown(const MouseEvent&) override { from = value.load(); }
    void mouseDrag(const MouseEvent& e) override { const float d = -(float)e.getDistanceFromDragStartY()/(float)getHeight()*(bend ? 2.4f : 1.4f); value = jlimit(bend ? -1.f : 0.f, 1.f, from+d); say(); repaint(); }
    void mouseUp(const MouseEvent&) override { if (bend) { value = 0; repaint(); } }
    void mouseDoubleClick(const MouseEvent&) override { value = 0; repaint(); }
    void mouseWheelMove(const MouseEvent&, const MouseWheelDetails& d) override { if (!bend) { value = jlimit(0.f, 1.f, value.load()+d.deltaY*.3f); say(); repaint(); } }
    void say() { lcd.showValue(bend ? "BEND" : "MG WHEEL", bend ? (value > 0 ? "+" : "") + String(roundToInt(value*100)) + "%" : String(roundToInt(value*100)) + "%"); }
    void poll() { if (value.load() != shown) repaint(); }
    const Artwork& art; Lcd& lcd; std::atomic<float>& value; bool bend; float from = 0, shown = 0;
};
}

// ---------------------------------------------------------------- about window
struct Unit6Editor::About : Component {
    About(Unit6Editor& e) : ed(e) {}
    Rectangle<float> box() const { return getLocalBounds().toFloat().withSizeKeepingCentre(760, 430); }
    Rectangle<float> shop() const { return { box().getCentreX()-150, box().getY()+312, 300, 26 }; }
    Rectangle<float> mail() const { return { box().getCentreX()-150, box().getY()+340, 300, 26 }; }
    void paint(Graphics& g) override {
        g.fillAll(Colours::black.withAlpha(.72f)); auto b = box(); const auto gold = Colour(0xffd9b45f), pale = Colour(0xffe6e6e8);
        g.setGradientFill(ColourGradient(Colour(0xff041a5c), b.getCentreX(), b.getY(), Colour(0xff010b33), b.getCentreX(), b.getBottom(), false)); g.fillRoundedRectangle(b, 8);
        g.setColour(Colour(0xff0a0a0d)); g.drawRoundedRectangle(b, 8, 10); g.setColour(Colours::white.withAlpha(.25f)); g.drawRoundedRectangle(b.reduced(5), 5, 1); g.drawRoundedRectangle(b.expanded(4.5f), 10, 1);
        for (auto c : { b.reduced(24).getTopLeft(), b.reduced(24).getTopRight(), b.reduced(24).getBottomLeft(), b.reduced(24).getBottomRight() }) { g.setGradientFill(ColourGradient(Colour(0xffb9b9bd), c.x-4, c.y-5, Colour(0xff3a3a3e), c.x+4, c.y+5, false)); g.fillEllipse(c.x-8, c.y-8, 16, 16); g.setColour(Colour(0xff0a0a0c)); g.fillRect(c.x-4.5f, c.y-1, 9.f, 2.f); g.fillRect(c.x-1, c.y-4.5f, 2.f, 9.f); }
        const float nw = 400, nh = nw*(float)ed.art->name.full.getHeight()/(float)ed.art->name.full.getWidth(); ed.art->name.draw(g, { b.getCentreX()-nw/2, b.getY()+58, nw, nh });
        auto line = [&](const String& t, float y, float s, Colour c) { g.setFont(Font(FontOptions(s, Font::bold)).withHorizontalScale(.86f).withExtraKerningFactor(.03f)); g.setColour(c); g.drawText(t, Rectangle<float>(b.getX(), b.getY()+y, b.getWidth(), s+8), Justification::centred, false); };
        line("SIX VOICE POLYPHONIC SYNTHESIZER", 138, 19, pale); line("VERSION " JucePlugin_VersionString, 166, 17, gold);
        ed.art->logo.draw(g, { b.getCentreX()-105, b.getY()+205, 210, 90.9f });
        line("ticcoross.gumroad.com", 312, 17, over == 1 ? Colours::white : gold); line("ticcoross@gmail.com", 340, 17, over == 2 ? Colours::white : gold); line("CLICK ANYWHERE TO CLOSE", 380, 12, pale.withAlpha(.5f));
    }
    void mouseMove(const MouseEvent& e) override { const int o = shop().contains(e.position) ? 1 : mail().contains(e.position) ? 2 : 0; if (o != over) { over = o; setMouseCursor(o ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor); repaint(); } }
    void mouseUp(const MouseEvent& e) override { if (shop().contains(e.position)) URL("https://ticcoross.gumroad.com/").launchInDefaultBrowser(); else if (mail().contains(e.position)) URL("mailto:ticcoross@gmail.com").launchInDefaultBrowser(); else { auto* p = &ed; MessageManager::callAsync([s = Component::SafePointer<Unit6Editor>(p)] { if (s) s->openAbout(false); }); } }
    Unit6Editor& ed; int over = 0;
};

// ---------------------------------------------------------------- editor
static const Rectangle<int> brandArea { 1175, 790, 555, 65 };
void Unit6Editor::Back::paint(Graphics& g) {
    ed.art->panel.draw(g, { 0, 0, (float)W, (float)H });
    g.setFont(Font(FontOptions(14.f, Font::bold)).withHorizontalScale(.86f)); g.setColour(Colour(0xffd9b45f)); g.drawText("v" JucePlugin_VersionString, Rectangle<float>(62, 832, 200, 18), Justification::centredLeft, false);
}
void Unit6Editor::Back::mouseUp(const MouseEvent& e) { if (brandArea.contains(e.getPosition())) ed.openAbout(true); }
void Unit6Editor::Back::mouseMove(const MouseEvent& e) { setMouseCursor(brandArea.contains(e.getPosition()) ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor); }
void Unit6Editor::openAbout(bool b) { if (!b) { about.reset(); return; } about = std::make_unique<About>(*this); panel.addAndMakeVisible(*about); about->setBounds(0, 0, W, H); }

Unit6Editor::Unit6Editor(Unit6Processor& p) : AudioProcessorEditor(p), proc(p) {
    addAndMakeVisible(panel); panel.setOpaque(true); lcd = std::make_unique<Lcd>(p); panel.addAndMakeVisible(*lcd); lcd->setBounds(1265, 558, 455, 180);
    auto& a = art.getObject(); auto& l = *lcd;
    auto knob = [&](const char* id, int x, int y, int d = 92, std::vector<float> stops = {}) { auto* k = controls.add(new Knob(p, a, l, id, std::move(stops))); panel.addAndMakeVisible(k); k->setBounds(x-d/2, y-d/2, d, d); };
    auto slide = [&](const char* id, float x, float y, float w, float h, int n, bool lowOnTop, int words) { const int x0 = (int)std::floor(x-w/2), y0 = (int)std::floor(y-h/2); auto* s = controls.add(new Switch(p, a, l, id, { x-w/2-(float)x0, y-h/2-(float)y0, w, h }, n, lowOnTop)); panel.addAndMakeVisible(s); s->setBounds(x0, y0, (int)std::ceil(w)+1+words, (int)h+1); };
    knob(ids::volume, 108, 150); knob(ids::tune, 265, 150); knob(ids::octave, 416, 150, 92, { -30, 0, 30 }); knob(ids::wave, 566, 150, 92, { -30, 0, 30 }); knob(ids::pw, 714, 150); knob(ids::pwmSpeed, 861, 150);
    knob(ids::cutoff, 1144, 150); knob(ids::resonance, 1318, 150); knob(ids::egInt, 1492, 150); knob(ids::kbdTrack, 1666, 150);
    knob(ids::attenuator, 123, 376, 60); knob(ids::bendRange, 254, 375); knob(ids::mgFreq, 405, 375); knob(ids::mgDelay, 540, 375); knob(ids::mgLevel, 675, 375);
    knob(ids::attack, 916, 375); knob(ids::decay, 1055, 375); knob(ids::sustain, 1194, 375); knob(ids::release, 1333, 375); knob(ids::effect, 1506, 385, 92, { -45, -15, 15, 45 }); knob(ids::effectSpeed, 1675, 375); knob(ids::arpSpeed, 747, 654, 86); { auto* k = controls.getLast(); polls.push_back([this, k, was = proc.syncOn.load()]() mutable { if (was != proc.syncOn) { was = proc.syncOn; k->repaint(); } }); }
    slide(ids::sub, 956, 155, 33, 80, 3, true, 84); slide(ids::vcaMode, 36, 377, 25, 58, 2, true, 36); slide(ids::mgDest, 767, 376, 32, 80, 3, true, 34);
    slide(ids::arpRange, 875, 654, 34, 80, 3, false, 50); slide(ids::arpMode, 1005, 654, 34, 80, 3, true, 76); slide(ids::arpLatch, 1156, 654, 34, 80, 2, false, 36);

    auto set = [this](const char* id, float v) { auto* q = proc.state.getParameter(id); const float n = q->convertTo0to1(v); if (approximatelyEqual(n, q->getValue())) return; q->beginChangeGesture(); q->setValueNotifyingHost(n); q->endChangeGesture(); };
    auto now = [this](const char* id) { return proc.state.getRawParameterValue(id)->load(); };
    auto say = [this](const char* id) { auto* q = proc.state.getParameter(id); lcd->showValue(q->getName(64), valueOf(*q)); };
    auto key = [&](float x, int colour, const char* name, std::function<void()> press, std::function<bool()> lit) { auto* k = new Key(a, colour, name); controls.add(k); panel.addAndMakeVisible(k); k->setBounds(roundToInt(x-27.5f), 628, 55, 94); k->press = std::move(press); polls.push_back([k, lit] { k->light(lit()); }); };
    // As on the original, choosing a key mode or the arpeggiator releases HOLD, and HOLD does nothing while the arpeggiator runs.
    key(295, 0, "Arpeggio", [=] { set(ids::hold, 0); set(ids::arp, now(ids::arp) > .5f ? 0.f : 1.f); say(ids::arp); }, [=] { return now(ids::arp) > .5f; });
    key(385, 1, "Hold", [=] { if (now(ids::arp) > .5f) { lcd->message("USE LATCH WITH ARPEGGIO"); return; } set(ids::hold, now(ids::hold) > .5f ? 0.f : 1.f); say(ids::hold); }, [=] { return now(ids::hold) > .5f; });
    int i = 0; for (auto m : { std::pair<float,int> { 458.67f, 2 }, { 532.33f, 1 }, { 606.f, 0 } }) { const int v = m.second; const char* names[] = { "Chord Memory", "Unison", "Poly" }; key(m.first, 2, names[i++], [=] { if ((int)now(ids::keyMode) != v) { set(ids::hold, 0); set(ids::keyMode, (float)v); } say(ids::keyMode); }, [=] { return (int)now(ids::keyMode) == v; }); }
    for (int n=0;n<2;n++) { auto* w = new Wheel(a, l, n ? p.mgWheel : p.bendWheel, n == 0); controls.add(w); panel.addAndMakeVisible(w); w->setBounds(n ? 145 : 52, 582, 64, 211); polls.push_back([w] { w->poll(); }); }

    timerCallback(); startTimerHz(30); panel.setSize(W, H);
    limits.setFixedAspectRatio((double)W/H); limits.setSizeLimits(710, 355, 2661, 1331); setConstrainer(&limits); setResizable(true, true);
    float s = p.editorScale; if (s <= 0) s = (float)p.presets.settings().getDoubleValue("scale", 0);
    if (s <= 0) { s = .75f; if (auto* d = Desktop::getInstance().getDisplays().getPrimaryDisplay()) s = jlimit(.5f, 1.f, jmin((float)d->userArea.getWidth()*.85f/W, (float)d->userArea.getHeight()*.8f/H)); }
    setSize(roundToInt(W*s), roundToInt(H*s));
}
Unit6Editor::~Unit6Editor() { stopTimer(); setConstrainer(nullptr); }
void Unit6Editor::resized() { const float s = (float)getWidth()/W; panel.setTransform(AffineTransform::scale(s, (float)getHeight()/H)); if (getWidth() > 0 && isShowing()) { proc.editorScale = s; proc.presets.settings().setValue("scale", s); } }
void Unit6Editor::timerCallback() { for (auto& f : polls) f(); }
