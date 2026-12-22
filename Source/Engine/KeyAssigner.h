// Key assigner: POLY rotation, UNISON, CHORD MEMORY, HOLD and arpeggiator.
#pragma once
#include <bitset>
#include <array>
#include <cstdint>
#include <algorithm>
namespace unit6 {
class KeyAssigner {
public:
    enum Mode { Poly, Unison, Chord }; enum Dir { Up, Down, UpDown }; enum Range { One, Two, Full };
    static constexpr int KEYS = 128, VOICES = 6;
    static constexpr double SCAN = .00576;        // seconds between calls of scan()
    int highest = 96;                             // top key, used by the arpeggiator's octave ranges
    int foldAbove = 108;                          // notes above this drop by octaves: 120 for 16', 108 for 8', 96 for 4'
    int sounding(int voice) const { int n = note[voice]; while (n > foldAbove) n -= 12; return n; }
    Dir dir = Up; Range range = One; bool latch = false;
    int note[VOICES] = {0,0,0,0,0,0}; bool gate[VOICES] = {}; bool restartClock = false;   // restartClock: a first key was pressed
    Mode mode() const { return m; } bool arpOn() const { return arp; } bool holdOn() const { return hold; }
    struct ChordShape { int offset[VOICES]; uint8_t mask; };
    ChordShape chordShape() const { ChordShape c; for (int i=0;i<VOICES;i++) c.offset[i] = chord[i]; c.mask = mask; return c; }
    void setChordShape(const ChordShape& c) { for (int i=0;i<VOICES;i++) chord[i] = c.offset[i]; mask = c.mask ? c.mask : 63; }
    void key(int k, bool down) { if (k >= 0 && k < KEYS) phys[k] = down; }
    void press(Mode want) { if (want != m) pend = want; }
    void pressHold() { pHold = true; } void pressArp() { pArp = true; }
    void tick() { tk = true; }                    // one arpeggiator clock pulse
    void scan() {
        readKeys(); buttons();
        if (arp && restart) { clear(); start(); restart = false; }
        if (arp) { bool t = tk, r = ready; tk = false; ready = t; if (t) clear(); else if (r) step(); return; }
        ready = tk; tk = false;
        if (m == Poly) poly(); else mono();
    }
private:
    void readKeys() {
        bool any = phys.any();
        if (any) { bool first = !anyBefore; if (first) { restart = true; tk = true; restartClock = true; } if (latch && arp && !first) keys |= phys; else keys = phys; }
        else if (!(latch && arp)) { keys = phys; restart = true; }
        anyBefore = any;
    }
    void clear() { g = 0; sound = false; show(); }
    void show() { uint8_t v = m == Chord ? g & mask : g; for (int i=0;i<VOICES;i++) gate[i] = v>>i&1; }
    void buttons() {
        if (pHold) { pHold = false; if (!arp) { hold = !hold; if (!hold) { ptr = 0; clear(); } } }
        if (pend >= 0) { Mode want = (Mode)pend; pend = -1; 
            if (want == Chord && m == Poly && !arp && g) { int lo = 999; for (int i=0;i<VOICES;i++) if (g>>i&1) lo = std::min(lo, note[i]); for (int i=0;i<VOICES;i++) chord[i] = note[i]-lo; mask = g; }
            m = want; hold = false; ptr = 0; clear(); recent.fill(-1); }
        if (pArp) { pArp = false; if (arp) { arp = false; clear(); } else { arp = true; hold = false; restartClock = true; start(); } }
    }
    int freeVoice() const { for (int n=0;n<VOICES;n++) { int i = (ptr+n)%VOICES; if (!(g>>i&1)) return i; } return -1; }
    void give(int k) { int i = freeVoice(); note[i] = k; g |= 1<<i; ptr = (i+1)%VOICES; sound = true; done[k] = true; show(); }
    // POLY: one new note at a time, voices in rotation; with all six busy the voice next in rotation is taken
    void poly() {
        bool wait = false; int events = 0;
        for (int k=0;k<KEYS && events<4;k++) { if (keys[k] == done[k]) continue; events++;
            if (keys[k]) { if (wait) continue; if (g == 63) { g &= ~(1<<ptr); sound = false; wait = true; } else if (sound) sound = false; else give(k); }   // several keys at once: every second one first, as in the original
            else { done[k] = false; if (!hold) for (int i=0;i<VOICES;i++) if (note[i] == k && (g>>i&1)) { g &= ~(1<<i); break; } if (!g) sound = false; } }
        show();
    }
    // UNISON and CHORD: last key wins; releasing it goes back to the latest key still held
    void mono() {
        bool wait = false; int events = 0;
        for (int k=0;k<KEYS && events<4;k++) { if (keys[k] == done[k]) continue; events++;
            if (keys[k]) { if (wait) continue; cur = k; if (sound) { again(k); wait = true; } else { g = 63; sound = true; for (int i=7;i>0;i--) recent[i] = recent[i-1]; recent[0] = k; done[k] = true; } }
            else { done[k] = false; if (hold) continue; int r = -1; for (int x : recent) if (x >= 0 && keys[x]) { r = x; break; }
                if (r < 0) { g = 0; sound = false; wait = true; } else { if (r != cur) again(r); wait = true; } } }
        for (int i=0;i<VOICES;i++) note[i] = cur+(m == Chord ? chord[i] : 0);
        show();
    }
    void again(int k) { done[k] = false; g = 0; sound = false; }
    // arpeggiator
    void start() { oct = 0; down = dir != Up; pos = -1; if (dir == Up) { pos = KEYS; oct = range == Full ? 5 : range == Two ? 1 : 0; } }
    int find(int from, int stepBy) const { for (int k=from;k>=0&&k<KEYS;k+=stepBy) if (keys[k]) return k; return -1; }
    void step() {
        if (dir == Up) down = false; else if (dir == Down) down = true;
        if (range == One) oct = 0; else if (range == Two) oct &= 1;
        int k = find(down ? pos-1 : pos+1, down ? -1 : 1), misses = 0;
        for (int guard=0;guard<64;guard++) {
            while (k < 0) { if (misses++) { clear(); return; } k = wrap(); }
            pos = k; int n = k+12*oct; if (n <= highest || oct == 0) { play(n, k); return; }
            misses = 0; if (dir == Up) k = wrap(), misses = 1; else k = find(down ? pos-1 : pos+1, down ? -1 : 1);
        }
        clear();
    }
    int wrap() {                                  // end of the keys: next octave, turn round or start again
        int top = range == Full ? 5 : 1;
        if (range != One) {
            if (!down) { if (oct < top) { oct++; return find(0, 1); } if (dir != UpDown) oct = 0; }
            else { if (oct > 0) { oct--; return find(KEYS-1, -1); } if (dir != UpDown) oct = top; } }
        if (dir == UpDown) down = !down;
        return down ? find(KEYS-1, -1) : find(0, 1);
    }
    void play(int n, int k) { if (m == Poly) { give(k); note[(ptr+VOICES-1)%VOICES] = n; } else { cur = n; g = 63; sound = true; for (int i=0;i<VOICES;i++) note[i] = n+(m == Chord ? chord[i] : 0); show(); } }
    std::bitset<KEYS> phys, keys, done; Mode m = Poly; int pend = -1; bool arp = false, hold = false, pHold = false, pArp = false;
    uint8_t g = 0, mask = 63; int chord[VOICES] = {}; int ptr = 0, cur = 36, oct = 0, pos = -1; bool sound = false, down = false, tk = false, ready = false, restart = false, anyBefore = false;
    std::array<int,8> recent{{-1,-1,-1,-1,-1,-1,-1,-1}};
};
}
