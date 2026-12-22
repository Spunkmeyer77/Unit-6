// UNIT 6 sound engine, portable C++17, header only. No plugin code, no added noise.
// Constants come from circuit simulation and measurements.
#pragma once
#include "Ssm2044.h"
#include "KeyAssigner.h"
#include <vector>
#include <algorithm>
#include <cstdint>
namespace unit6 {
constexpr double PI2 = 6.283185307179586;
inline double lerpTable(double x, const double* xs, const double* ys, int n) {
    if (x <= xs[0]) return ys[0]; for (int i=1;i<n;i++) if (x <= xs[i]) return ys[i-1]+(ys[i]-ys[i-1])*(x-xs[i-1])/(xs[i]-xs[i-1]); return ys[n-1]; }
struct Params {                                   // knobs 0..10 unless noted
    int octave = 1;                               // 0: 16'  1: 8'  2: 4'
    int wave = 0;                                 // 0 saw, 1 pulse, 2 PWM
    double pw = 0, pwmSpeed = 5; int sub = 0;     // sub 0 off, 1, 2 octaves
    double cutoff = 10, resonance = 0, egInt = 0, kbdTrack = 0;   // egInt -10..10
    double attack = 0, decay = 10, sustain = 10, release = 0;
    bool vcaGate = false; double volume = 1;      // volume: linear
    double mgFreq = 5, mgDelay = 0, mgLevel = 0, mgWheel = 0; int mgDest = 0;  // 0 VCO, 1 VCF, 2 VCA
    int effect = 0; double effectSpeed = 5;       // 0 off, 1 chorus, 2 phase, 3 ensemble
    double variation = 1;                         // small differences between the six voices, 0..2
    double tuneCents = 0;
    int arpDir = 0, arpRange = 0;                 // 0 up 1 down 2 up/down; 0 one octave 1 two 2 full
    bool arpLatch = false; double arpHz = 6;      // real knob: 0.4 to 40 Hz
    bool hostClock = false;                       // true: the arpeggiator steps only when pulse() is called
    bool tightKeys = true;                        // false: the 6 ms key scan of the original hardware, true: no delay
    double unisonDetune = 8;                      // cents, estimated
};
inline double tauDR(double k) { return 10.7*std::pow(10., -.466*(10-k)); }
inline double tauA(double k) { return 17.4*std::pow(10., -.448*(10-k)); }
struct Biquad { double b0=0,b1=0,b2=0,a1=0,a2=0,z1=0,z2=0;
    void sallenKey(double sr) { const double R=12e3,C1=1200e-12,C2=680e-12,k=2*sr,A=R*R*C1*C2*k*k,B=2*R*C2*k,n=1/(A+B+1); b0=n;b1=2*n;b2=n;a1=(2-2*A)*n;a2=(A-B+1)*n; }
    double run(double x) { double y=b0*x+z1; z1=b1*x-a1*y+z2; z2=b2*x-a2*y; return y; } };
struct HighPass { double a=0,x1=0,y1=0; void set(double tau,double sr){a=std::exp(-1/(tau*sr));} double run(double x){y1=a*y1+.5*(1+a)*(x-x1);x1=x;return y1;} };
struct Voice {
    Ssm2044 f; HighPass couple; double ph=0, E=0, amp=0, w=0, freq=0; int subN=0, note=60; bool gate=false, decaying=false;
    double dCents=0, dCut=0;
    static double blep(double t, double dt) { if (t<dt) { t/=dt; return t+t-t*t-1; } if (t>1-dt) { t=(t-1)/dt; return t*t+t+t+1; } return 0; }
};
class Engine {
public:
    Params p;
    void prepare(double sampleRate) {
        fs = sampleRate; os = fs > 150000 ? 1 : fs > 70000 ? 2 : 4; sr = fs*os; h = 1/sr;
        static const double dp[6] = {-1.1,.6,1.4,-.5,-1.6,.9}, dc[6] = {-18,22,7,-26,12,30};   // cents
        for (int i=0;i<6;i++) { v[i] = Voice(); v[i].couple.set(10e-6*4920, sr); v[i].dCents = dp[i]; v[i].dCut = dc[i]; v[i].ph = .137*i; v[i].f.u[0] = 1e-6*(i+1); }
        for (auto* b : {&pre1,&pre2,&pre3,&pre4}) { *b = Biquad(); b->sallenKey(sr); }
        for (auto& r : post) for (auto& b : r) { b = Biquad(); b.sallenKey(sr); }
        hpDry.set(100e3*.033e-6, sr); hpWet.set(150e3*.033e-6, sr);
        size_t n = 1; while (n < sr*.03) n <<= 1; line.assign(n, 0.); mask = n-1; wp = 0;
        taps = os == 1 ? 1 : 24*os+1; fir.assign(taps, 1.); double s = 0;
        if (os > 1) for (int i=0;i<taps;i++) { double t = i-(taps-1)/2., x = .5*.92*2/os; fir[i] = (t==0?x:std::sin(PI2/2*x*t)/(PI2/2*t))*(.42+.5*std::cos(PI2*t/(taps-1))+.08*std::cos(2*PI2*t/(taps-1))); s += fir[i]; }
        if (os > 1) for (auto& c : fir) c /= s; hist.assign(taps, 0.); hpos = 0;
        vc = 2; vC = o = 0; y1 = y2 = pIn = pAu = 0; fo = 1000; ie = 1e-5; mgT = 0; mgPh = pwmPh = .25; fxSlow = 0; fxFast = 0; fxPh = 0; gain = 0; iq = 0; first = true;
    }
    void noteOn(int note) { keys.key(note, true); scanLeft = 0; }
    void noteOff(int note) { keys.key(note, false); scanLeft = 0; }
    void allOff() { for (int k=0;k<KeyAssigner::KEYS;k++) keys.key(k, false); }
    KeyAssigner keys;                             // keys.press(Poly / Unison / Chord), pressHold(), pressArp()
    double pitchBendCents = 0;
    // One step of an outside clock. A first key plays at once, so a pulse coming right after it is skipped.
    void pulse(double stepSeconds) { if (sinceFirst < .5*stepSeconds) return; keys.tick(); scanLeft = 0; }
    void process(float* out, int n) { for (int i=0;i<n;i++) out[i] = (float)tick(); }
    double tick() {
        const double dt = 1/fs; assignKeys(dt);
        // MG and PWM oscillators
        static const double kx[5] = {0,2.5,5,7.5,10}, ky[5] = {-1.522879,-.690370,.505150,1.214844,1.698970};
        mgT += dt; mgPh += std::pow(10., lerpTable(p.mgFreq,kx,ky,5))*dt; mgPh -= std::floor(mgPh);
        double wait = p.mgDelay > 0 ? 1.7*std::pow(p.mgDelay/5, 2.56) : 0, fade = wait > 0 ? std::clamp((mgT-wait)/.08, 0., 1.) : 1;
        const double mgAmt = std::min(p.mgLevel+p.mgWheel, 10.); double lfo = (2*std::fabs(2*mgPh-1)-1)*std::min(fade*p.mgLevel+p.mgWheel, 10.)/10;
        pwmPh += (p.pwmSpeed*2.04+.05)*dt; pwmPh -= std::floor(pwmPh);
        double tri = std::fabs(2*pwmPh-1), duty = p.wave == 2 ? .5-(p.pw/10)*(.607-.461*tri) : .5-.05*p.pw; duty = std::clamp(duty, 0., .5);
        double iq1 = 65e-6*p.resonance; static const double mx[4] = {.6,2.4,7,10}, my[4] = {0,5.9,5.5,4.1};
        double g1 = SC*std::pow(10., lerpTable(p.resonance,mx,my,4)/20)*p.volume; if (first) { iq = iq1; gain = g1; }
        double sm = 1-std::exp(-dt/.004); iq += sm*(iq1-iq); gain += sm*(g1-gain);
        const double ta = tauA(p.attack), td = tauDR(p.decay), tr = tauDR(p.release), ka = 1-std::exp(-dt/ta), kd = 1-std::exp(-dt/td), kr = 1-std::exp(-dt/tr);
        static const double spread[6] = {0,1,-1,.5,-.5,.2};
        double w0[6], w1[6], a0[6], a1[6]; bool on[6];
        for (int i=0;i<6;i++) { Voice& x = v[i];
            if (x.gate) { if (!x.decaying) { x.E += (1.36-x.E)*ka; if (x.E >= 1) { x.E = 1; x.decaying = true; } } else x.E += (p.sustain/10-x.E)*kd; } else x.E -= x.E*kr;
            double A = std::max(x.E-.06, 0.)/.94; if (p.vcaGate) { double t = x.gate ? 1 : 0; A = x.amp+(t-x.amp)*(1-std::exp(-dt/.0015)); }
            if (p.mgDest == 2) A *= 1+.5*(lfo-mgAmt/10);                       // depth not measured
            on[i] = A > 0 || x.amp > 0 || (p.vcaGate && x.gate); a0[i] = x.amp; a1[i] = A; x.amp = A;
            double cents = p.tuneCents+pitchBendCents+x.dCents*p.variation+(keys.mode() == KeyAssigner::Unison ? spread[i]*p.unisonDetune : 0)+(p.mgDest == 0 ? 206*lfo : 0);
            x.freq = 440*std::exp2((x.note-69)/12.+(p.octave-1)+cents/1200);
            double oct = 1.98*(p.cutoff-5)+.86*p.egInt*x.E+(p.mgDest == 1 ? 5.44*lfo : 0)+p.kbdTrack/10*(x.note-36)/12.+x.dCut*p.variation/1200;
            double raw = 208*std::exp2(oct), q = raw/12900, fc = q > 40 ? 12900 : raw/std::cbrt(1+q*q*q); fc = std::max(fc, 6.);
            w0[i] = x.w > 0 ? x.w : PI2*fc; w1[i] = PI2*fc; x.w = w1[i]; }
        first = false;
        if (fxOn != p.effect) { fxOn = p.effect; }
        for (int s=0;s<os;s++) {
            double k = (s+1.)/os, sum = 0;
            for (int i=0;i<6;i++) { if (!on[i]) continue; Voice& x = v[i]; double d = x.freq*h, in = 0;
                x.ph += d; if (x.ph >= 1) { x.ph -= 1; x.subN = (x.subN+1)&3; }
                if (p.wave == 0) in = (x.ph-.5-.5*Voice::blep(x.ph,d))*.042;
                else if (duty*1 > 4e-6*x.freq) { double t2 = x.ph-duty; if (t2 < 0) t2 += 1; in = .5*.66*.042*((x.ph < duty ? 1 : -1)+Voice::blep(x.ph,d)-Voice::blep(t2,d)); }
                else in = -.5*.66*.042;
                if (p.sub) { double sp = p.sub == 1 ? ((x.subN&1)+x.ph)/2 : (x.subN+x.ph)/4, sd = d/(p.sub == 1 ? 2 : 4), s2 = sp < .5 ? sp+.5 : sp-.5; in += .5*.42*.042*((sp < .5 ? 1 : -1)+Voice::blep(sp,sd)-Voice::blep(s2,sd)); }
                double y = x.f.step(x.couple.run(in), w0[i]+(w1[i]-w0[i])*k, iq, h); sum += y*(a0[i]+(a1[i]-a0[i])*k); }
            double tp4 = -sum*gain*TP4, au = effects(tp4), y = outputFilter(au, tp4)/TP4;
            hist[hpos] = y; if (++hpos == taps) hpos = 0;
        }
        double y = 0; int j = hpos; for (int i=0;i<taps;i++) { y += fir[i]*hist[j]; if (++j == taps) j = 0; }
        return y;
    }
    // True when every voice has finished. After about a second of this the output is zero and idle() can replace tick().
    bool resting() const { for (auto& x : v) if (x.gate || x.amp > 0) return false; return true; }
    // Runs only the keys and the free-running oscillators for one sample. Returns true when a voice starts.
    bool idle() {
        const double dt = 1/fs; assignKeys(dt); mgT += dt;
        auto adv = [](double& p0, double d) { p0 += d; p0 -= std::floor(p0); };
        adv(pwmPh, (p.pwmSpeed*2.04+.05)*dt); adv(fxSlow, .239*dt); adv(fxFast, 5.165*dt);
        for (auto& x : v) if (x.gate) return true; return false;
    }
    int latency() const { return (taps-1)/2/os; }
    double outputCutoff() const { return fo; }
    static constexpr double TP4 = 1.319; double SC = SCALE;
    static constexpr double SCALE = 604.;                                          // converter current to recording level
private:
    void assignKeys(double dt) {
        keys.dir = (KeyAssigner::Dir)p.arpDir; keys.range = (KeyAssigner::Range)p.arpRange; keys.latch = p.arpLatch; keys.foldAbove = p.octave == 0 ? 120 : p.octave == 2 ? 96 : 108;
        sinceFirst += dt; if (keys.arpOn() && !p.hostClock) { arpPh += p.arpHz*dt; if (arpPh >= 1) { arpPh -= std::floor(arpPh); keys.tick(); } }
        if ((scanLeft -= dt) > 0) return;
        scanLeft = p.tightKeys && (!keys.arpOn() || p.hostClock) ? .0003 : KeyAssigner::SCAN;
        bool any = false; for (auto& x : v) any |= x.gate;
        keys.scan(); if (keys.restartClock) { keys.restartClock = false; arpPh = 0; sinceFirst = 0; }
        for (int i=0;i<6;i++) { if (keys.gate[i] && !v[i].gate) { v[i].decaying = false; if (!any) mgT = 0; } v[i].gate = keys.gate[i]; if (keys.gate[i]) v[i].note = keys.sounding(i); }
    }
    double scanLeft = 0, arpPh = 0, sinceFirst = 1e9;
    double effects(double x) {
        if (p.effect == 0) { line[wp] = 0; wp = (wp+1)&mask; return x; }
        line[wp] = pre2.run(pre1.run(x)); double out = 0; const double sp = p.effectSpeed;
        auto tap = [&](double ms) { double d = ms*1e-3*sr; size_t i = (size_t)d; double f = d-i; return line[(wp-i)&mask]*(1-f)+line[(wp-i-1)&mask]*f; };
        if (p.effect == 3) { static const double dx[3] = {0,5,10}, dy[3] = {.79,.907,1.025}, of[3] = {0,-.12,.01}; double us = lerpTable(sp,dx,dy,3), w = 0;
            fxSlow += .239*h; fxFast += 5.165*h; fxSlow -= std::floor(fxSlow); fxFast -= std::floor(fxFast);
            for (int i=0;i<3;i++) w += tap(2.8+1.58*std::exp(-(of[i]+us*std::sin(PI2*(fxSlow+i/3.))+us/12.8*std::sin(PI2*(fxFast+i/3.)))));
            out = .763*post[0][1].run(post[0][0].run(w)); }
        else { static const double M[2][2][4] = {{{1.501,.908,.280,.38},{5.697,.910,.152,.86}},{{1.154,-.159,.732,.19},{5.861,-.496,.282,.88}}};
            const auto& m = M[p.effect-1]; double k = (sp-2)/6, r = std::max(m[0][0]+(m[1][0]-m[0][0])*k,.09), c = m[0][1]+(m[1][1]-m[0][1])*k, dd = m[0][2]*std::pow(m[1][2]/m[0][2],k), rn = std::clamp(m[0][3]+(m[1][3]-m[0][3])*k,0.,1.);
            fxPh += r*h; fxPh -= std::floor(fxPh); double l = (1-rn)*(2*std::fabs(2*fxPh-1)-1)+rn*std::cos(PI2*fxPh);
            double w = .89*post[0][1].run(post[0][0].run(tap(std::exp(c+dd*l))));
            out = p.effect == 1 ? 10/12.*(hpDry.run(x)+hpWet.run(w)*100/150) : .9*10/12.*(x+w*100/75); }
        wp = (wp+1)&mask; return out;
    }
    double outputFilter(double au, double x) {                                      // level follower IC11 / D23 / C40 / Q14 / Q27 and IC15
        const int N = 8; const double dt = h/N, VT = .02585, off = 15.*330e3/4.7e6, KF = p.effect == 0 ? 25.8 : p.effect == 3 ? 25.8*.45 : 25.8*.57;
        double vd = VT*std::log(ie/1e-14+1)+VT*std::log((ie+14.4e-6)/2e-14+1); ie = std::max(1e-9, .8*ie+.2*std::max((vc-vd+.401)/8.2e3, 1e-9)); fo = KF*(ie+14.4e-6)*1e6;
        for (int j=1;j<=N;j++) { double in = pIn+(x-pIn)*j/N, i1 = (in-vC)/1e3; vC += i1/.015e-6*dt;
            double t = std::clamp(-330e3*(i1+in/33e3)+off, -13.5, 13.5), s = std::clamp((t-o)*PI2*35e3, -4e6, 4e6); o += s*dt;
            double ic = o > vc ? (o-vc)/2.2e3 : 0, ib = std::max(vc-1.2, 0.)/8.2e3/250; vc += (ic-vc/100e3-ib)/1e-6*dt; }
        double a = 1-std::exp(-PI2*std::min(fo, 60e3)*h*.5);
        for (int j=1;j<=2;j++) { double in = pAu+(au-pAu)*j*.5; y1 += a*(in-y1); y2 += a*(y1-y2); }
        pIn = x; pAu = au; return y2;
    }
    double fs=48000, sr=192000, h=1/192000.; int os=4; Voice v[6]; bool first=true;
    double iq=0, gain=0, mgT=0, mgPh=0, pwmPh=0, fxSlow=0, fxFast=0, fxPh=0; int fxOn=0;
    std::vector<double> line, fir, hist; size_t mask=0, wp=0; int taps=1, hpos=0;
    Biquad pre1, pre2, pre3, pre4, post[1][2]; HighPass hpDry, hpWet;
    double vc=2, vC=0, o=0, y1=0, y2=0, pIn=0, pAu=0, fo=1000, ie=1e-5;
};
}
