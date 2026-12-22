#include "Lcd.h"
#include "BinaryData.h"
using namespace juce;
static const Colour INK { 0xff232c12 };

Font Lcd::font(float h) { static const Typeface::Ptr face = Typeface::createSystemTypefaceFor(BinaryData::VT323_ttf, BinaryData::VT323_ttfSize); return Font(FontOptions(face).withHeight(h)); }

Lcd::Lcd(Unit6Processor& p) : proc(p) {
    addChildComponent(entry); entry.setFont(font(44)); entry.setJustification(Justification::centred); entry.setInputRestrictions(24); entry.setSelectAllWhenFocused(true);
    for (auto id : { TextEditor::backgroundColourId, TextEditor::outlineColourId, TextEditor::focusedOutlineColourId, TextEditor::shadowColourId }) entry.setColour(id, Colours::transparentBlack);
    entry.setColour(TextEditor::textColourId, INK); entry.setColour(TextEditor::highlightColourId, INK.withAlpha(.25f)); entry.setColour(TextEditor::highlightedTextColourId, INK); entry.setColour(CaretComponent::caretColourId, INK);
    entry.onReturnKey = [this] { confirmName(); }; entry.onEscapeKey = [this] { go(Page::Main); };
    build(); startTimerHz(20);
}
Lcd::~Lcd() { stopTimer(); }
void Lcd::resized() { entry.setBounds(14, 62, getWidth()-28, 52); build(); }
void Lcd::showValue(const String& n, const String& v) { if (page != Page::Main) return; valueName = n.toUpperCase(); valueText = v; valueUntil = Time::getMillisecondCounter()+1300; repaint(); }
void Lcd::message(const String& t) { note = t; noteUntil = Time::getMillisecondCounter()+1800; repaint(); }
void Lcd::timerCallback() {
    const auto now = Time::getMillisecondCounter(); bool draw = false;
    if (valueUntil && now > valueUntil) { valueUntil = 0; draw = true; }
    if (noteUntil && now > noteUntil) { noteUntil = 0; draw = true; }
    auto s = proc.presets.name() + String(proc.presets.index()) + (proc.presets.edited() ? "*" : ""); if (s != last) { last = s; build(); draw = true; }
    if (draw) repaint();
}
void Lcd::go(Page p) {
    page = p; valueUntil = 0; noteUntil = 0; hover = -1; auto& ps = proc.presets;
    if (p == Page::Browse) { ps.rescan(); refreshRows(); auto it = std::find(rows.begin(), rows.end(), ps.index()); top = it == rows.end() ? 0 : jlimit(0, jmax(0, (int)rows.size()-ROWS), (int)(it-rows.begin())-2); }
    const bool typing = p == Page::NameNew || p == Page::NameChange; entry.setVisible(typing);
    if (typing) { entry.setText(p == Page::NameNew ? ps.freeName(ps.name()) : ps.name(), false); entry.grabKeyboardFocus(); entry.selectAll(); }
    build(); repaint();
}
void Lcd::refreshRows() { rows.clear(); auto& ps = proc.presets; for (int i=0;i<(int)ps.sounds().size();i++) { const auto& s = ps.sounds()[(size_t)i]; if (tab == Tab::Favourites ? ps.favourite(i) : tab == Tab::User ? s.user : !s.user && s.set == (tab == Tab::Set1 ? 1 : 2)) rows.push_back(i); } top = jlimit(0, jmax(0, (int)rows.size()-ROWS), top); }
void Lcd::tabForCurrent() { auto& ps = proc.presets; const int i = ps.index(); tab = i < 0 ? Tab::Set1 : ps.isUser() ? Tab::User : ps.sounds()[(size_t)i].set == 2 ? Tab::Set2 : Tab::Set1; }
void Lcd::confirmName() {
    auto r = page == Page::NameNew ? proc.presets.saveAs(entry.getText()) : proc.presets.rename(entry.getText());
    if (r.failed()) { message(r.getErrorMessage()); return; } const bool isNew = page == Page::NameNew; go(Page::Main); message(isNew ? "SAVED" : "RENAMED");
}
void Lcd::build() {
    zones.clear(); const float w = (float)getWidth(), h = (float)getHeight(); auto& ps = proc.presets;
    auto foot = [&](std::vector<std::pair<String, std::function<void()>>> b) { const float bw = w/(float)b.size(); for (size_t i=0;i<b.size();i++) zones.push_back({ { bw*(float)i, h-42, bw, 40 }, b[i].first, b[i].second }); };
    if (page == Page::Main) {
        foot({ { "BROWSE", [this] { tabForCurrent(); go(Page::Browse); } },
               { "SAVE", [this] { go(proc.presets.isUser() ? Page::SaveMenu : Page::NameNew); } },
               { "RENAME", [this] { if (proc.presets.isUser()) go(Page::NameChange); else message("FACTORY SOUND: USE SAVE"); } } });
        zones.push_back({ { 0, 46, 48, 78 }, "<", [this] { proc.presets.step(-1); } });
        zones.push_back({ { w-48, 46, 48, 78 }, ">", [this] { proc.presets.step(1); } });
        zones.push_back({ { 48, 46, w-96, 78 }, "", [this] { tabForCurrent(); go(Page::Browse); } });
    } else if (page == Page::Browse) {
        const char* n[] = { "SET 1", "SET 2", "USER", "FAVOURITES" }; const float x[] = { 10, 82, 154, 218 }, ww[] = { 70, 70, 62, 132 };
        for (int i=0;i<4;i++) zones.push_back({ { x[i], 2, ww[i], 34 }, n[i], [this, i] { tab = (Tab)i; top = 0; refreshRows(); build(); repaint(); } });
        zones.push_back({ { w-84, 2, 78, 34 }, "CLOSE", [this] { go(Page::Main); } });
    } else if (page == Page::SaveMenu) foot({ { "REPLACE", [this] { auto r = proc.presets.overwrite(); go(Page::Main); message(r.wasOk() ? "SAVED" : r.getErrorMessage()); } }, { "SAVE AS NEW", [this] { go(Page::NameNew); } }, { "CANCEL", [this] { go(Page::Main); } } });
    else if (page == Page::Remove) foot({ { "DELETE", [this] { const bool ok = proc.presets.remove(target); go(Page::Browse); message(ok ? "MOVED TO TRASH" : "CANNOT DELETE"); } }, { "CANCEL", [this] { go(Page::Browse); } } });
    else { foot({ { "OK", [this] { confirmName(); } }, { "CANCEL", [this] { go(Page::Main); } } }); pick = [this] { confirmName(); }; }
    ignoreUnused(ps);
}
void Lcd::text(Graphics& g, const String& t, Rectangle<float> r, float h, Justification j, float a) const {
    auto f = font(h); const float tw = GlyphArrangement::getStringWidth(f, t); if (tw > r.getWidth()) f.setHorizontalScale(jmax(.55f, r.getWidth()/tw));
    g.setFont(f); g.setColour(INK.withAlpha(.13f*a)); g.drawText(t, r.translated(1.6f, 1.8f), j, false); g.setColour(INK.withAlpha(a)); g.drawText(t, r, j, false);
}
static String placeText(const PresetManager& ps) {
    if (ps.index() < 0) return "---"; const auto& all = ps.sounds(); if (!ps.isUser()) return all[(size_t)ps.index()].place;
    int n = 0, me = 0; for (int i=0;i<(int)all.size();i++) if (all[(size_t)i].user) { n++; if (i == ps.index()) me = n; } return String(me) + " / " + String(n);
}
void Lcd::paint(Graphics& g) {
    const float w = (float)getWidth(), h = (float)getHeight(); auto& ps = proc.presets; const auto C = Justification::centred;
    auto rule = [&](float y) { g.setColour(INK.withAlpha(.85f)); g.fillRect(14.f, y, w-28, 1.5f); };
    auto button = [&](const Zone& z, int i, float size) { if (hover == i) { g.setColour(INK); g.fillRect(z.r.reduced(5, 5)); g.setFont(font(size)); g.setColour(Colour(0xffcdd27a)); g.drawText(z.text, z.r, C, false); } else text(g, z.text, z.r, size, C); };
    if (noteUntil) { text(g, note, { 14, 50, w-28, 70 }, 40, C); if (page == Page::Main) { rule(44); rule(h-44); } if (page == Page::Browse) return; }
    if (page == Page::Browse) {
        rule(37);
        for (int i=0;i<5;i++) { const auto& z = zones[(size_t)i]; const bool sel = i < 4 && i == (int)tab;
            if (sel) { g.setColour(INK); g.fillRect(z.r.reduced(1, 4)); g.setFont(font(27)); g.setColour(Colour(0xffcdd27a)); g.drawText(z.text, z.r, C, false); } else button(z, i, 27); }
        if (rows.empty()) text(g, tab == Tab::User ? "NO USER SOUNDS YET" : "NO FAVOURITES YET", { 14, 74, w-28, 50 }, 32, C);
        for (int i=0;i<ROWS && top+i<(int)rows.size();i++) { const int s = rows[(size_t)(top+i)]; auto r = rowArea(i); const bool now = s == ps.index();
            if (hover == 100+i || now) { g.setColour(INK.withAlpha(now ? .2f : .1f)); g.fillRect(r); }
            Path star; star.addStar({ r.getX()+15, r.getCentreY() }, 5, 3.6f, 8.2f); g.setColour(INK.withAlpha(ps.favourite(s) ? 1.f : .28f)); if (ps.favourite(s)) g.fillPath(star); else g.strokePath(star, PathStrokeType(1.2f));
            text(g, ps.sounds()[(size_t)s].user ? String(i+top+1).paddedLeft('0', 3) : ps.sounds()[(size_t)s].place, r.withTrimmedLeft(34).withWidth(44), 27, Justification::centredLeft, .7f);
            text(g, ps.sounds()[(size_t)s].name, r.withTrimmedLeft(80).withTrimmedRight(74), 27, Justification::centredLeft);
            if (ps.sounds()[(size_t)s].user) text(g, "DELETE", r.removeFromRight(70), 24, C, hover == 100+i ? 1.f : .45f); }
        if ((int)rows.size() > ROWS) { const float th = ROWS*27.f, k = th*ROWS/(float)rows.size(), y = 40+(th-k)*(float)top/(float)((int)rows.size()-ROWS); g.setColour(INK.withAlpha(.18f)); g.fillRect(w-18, 40.f, 6.f, th); g.setColour(INK); g.fillRect(w-18, y, 6.f, k); }
        return;
    }
    rule(44); rule(h-44);
    if (page == Page::Main && valueUntil) text(g, valueName, { 14, 4, w-28, 38 }, 32, C);
    else if (page == Page::Main) {
        text(g, ps.index() < 0 ? String("UNSAVED") : ps.isUser() ? String("USER") : "SET " + String(ps.sounds()[(size_t)ps.index()].set), { 18, 4, 160, 38 }, 30, Justification::centredLeft);
        if (ps.edited()) text(g, "EDITED", { w/2-60, 4, 120, 38 }, 26, C, .75f);
        text(g, placeText(ps), { w-198, 4, 180, 38 }, 30, Justification::centredRight);
    }
    else text(g, page == Page::SaveMenu ? "SAVE SOUND" : page == Page::Remove ? "DELETE SOUND?" : page == Page::NameNew ? "NAME OF NEW SOUND" : "NEW NAME", { 14, 4, w-28, 38 }, 32, C);
    if (!noteUntil) {
        if (page == Page::Main && valueUntil) text(g, valueText, { 14, 48, w-28, 82 }, 62, C);
        else if (page == Page::Main) { text(g, ps.name(), { 50, 48, w-100, 82 }, 60, C);
            for (int s : { -1, 1 }) { Path p; const float x = s < 0 ? 22.f : w-22.f, y = 89; p.addTriangle(x+s*9.f, y, x-s*7.f, y-12, x-s*7.f, y+12); g.setColour(INK.withAlpha(hover == (s < 0 ? 3 : 4) ? 1.f : .8f)); g.fillPath(p); } }
        else if (page == Page::SaveMenu) text(g, ps.name(), { 14, 48, w-28, 82 }, 52, C);
        else if (page == Page::Remove && isPositiveAndBelow(target, (int)ps.sounds().size())) text(g, ps.sounds()[(size_t)target].name, { 14, 48, w-28, 82 }, 52, C);
        else if (entry.isVisible()) { g.setColour(INK.withAlpha(.5f)); g.fillRect(60.f, 116.f, w-120, 1.5f); }
    }
    const int buttons = page == Page::Main || page == Page::SaveMenu ? 3 : 2; for (int i=0;i<buttons && i<(int)zones.size();i++) button(zones[(size_t)i], i, 31);
}
static int rowAt(Point<float> p) { return p.y >= 40 && p.y < 40+5*27 ? (int)((p.y-40)/27) : -1; }
void Lcd::mouseMove(const MouseEvent& e) { int now = -1; for (int i=0;i<(int)zones.size();i++) if (zones[(size_t)i].r.contains(e.position)) { now = i; break; } if (page == Page::Browse && now < 0) if (int r = rowAt(e.position); r >= 0 && top+r < (int)rows.size()) now = 100+r; if (now != hover) { hover = now; repaint(); } setMouseCursor(now >= 0 ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor); }
void Lcd::mouseExit(const MouseEvent&) { hover = -1; repaint(); }
void Lcd::mouseDown(const MouseEvent& e) { dragged = false; dragFrom = e.position.y; dragTop = top; }
void Lcd::mouseDrag(const MouseEvent& e) { if (page != Page::Browse || (int)rows.size() <= ROWS) return; const float d = e.position.y-dragFrom; if (std::abs(d) > 6) dragged = true; if (!dragged) return; const int n = (int)rows.size()-ROWS;
    const bool bar = (float)e.getMouseDownX() > (float)getWidth()-26; top = jlimit(0, n, dragTop+(bar ? roundToInt(d*(float)rows.size()/(ROWS*27.f)) : -roundToInt(d/27))); repaint(); }
void Lcd::mouseUp(const MouseEvent& e) {
    if (dragged) return;
    for (auto& z : zones) if (z.r.contains(e.position)) { auto act = z.act; if (act) act(); repaint(); return; }
    if (page == Page::Browse) if (int r = rowAt(e.position); r >= 0 && top+r < (int)rows.size() && e.position.x < (float)getWidth()-26) { const int s = rows[(size_t)(top+r)]; auto a = rowArea(r);
        if (e.position.x < a.getX()+32) { proc.presets.toggleFavourite(s); if (tab == Tab::Favourites) refreshRows(); }
        else if (proc.presets.sounds()[(size_t)s].user && e.position.x > a.getRight()-70) { target = s; go(Page::Remove); }
        else proc.presets.load(s);
        repaint(); }
}
void Lcd::mouseDoubleClick(const MouseEvent& e) { if (page == Page::Browse && rowAt(e.position) >= 0 && e.position.x > 60 && e.position.x < (float)getWidth()-100) go(Page::Main); }
void Lcd::mouseWheelMove(const MouseEvent&, const MouseWheelDetails& d) { if (page != Page::Browse || d.deltaY == 0) return; top = jlimit(0, jmax(0, (int)rows.size()-ROWS), top+(d.deltaY < 0 ? 1 : -1)); repaint(); }
