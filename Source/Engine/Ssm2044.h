// Real-time SSM2044 low-pass filter. Equations derived from a transistor-level circuit simulation:
//   mirror stages   u' = w (x - tanh u),  y = tanh u          (C between two Wilson mirror inputs, constant current sum)
//   output stage    u4' = w (y3 - tanh u4)                    (C4 across the feedback stage, gain G)
//   resonance pair  Iq tanh(KT u4) into the two input resistors
#pragma once
#include <cmath>
namespace unit6 {
struct Ssm2044 {
    static constexpr double VT = 0.025865, RIP = 210.16, RIM = 219.85, G = 24.3;
    double qcal = 0.94, KT = 2.45, gin = 1.0, rb = 255, rbd = 120;   // small-signal losses of the real transistors, trimmed against the SPICE model. rb: 43.7k over the base-current gain of the resonance pair
    double u[4] = {0,0,0,0}, xin = 0;
    // continued fraction of tanh, error below 2e-5 for |x| < 3 and 3e-4 below 4
    static inline double th(double x) { x = x > 4.9 ? 4.9 : x < -4.9 ? -4.9 : x; double q = x*x;
        return x*(135135+q*(17325+q*(378+q)))/(135135+q*(62370+q*(3150+28*q))); }
    inline void f(const double* s, double vin, double w, double iq, double* d) const {
        double t = th(KT*s[3]), a = 0.5*iq*qcal;
        double vd = vin - a*((1+t)*RIP - (1-t)*RIM);
        vd *= gin; double y1 = th(s[0]), y2 = th(s[1]), y3 = th(s[2]);
        d[0] = w*(th(vd/(2*VT)) - y1); d[1] = w*(y1 - y2); d[2] = w*(y2 - y3); double g0 = G*2*VT; d[3] = w*(y3 - th(s[3]))*g0/(g0 + rbd*iq*KT*(1-t*t));
    }
    // vin: volts at the chip pin, w: 2 pi fc, iq: resonance current (A), h: time step. Returns converter current (A)
    double step(double vin, double w, double iq, double h) {
        double k1[4], k2[4], k3[4], k4[4], s[4], vm = 0.5*(xin+vin);
        f(u, xin, w, iq, k1);            for (int i=0;i<4;i++) s[i] = u[i]+0.5*h*k1[i];
        f(s, vm, w, iq, k2);             for (int i=0;i<4;i++) s[i] = u[i]+0.5*h*k2[i];
        f(s, vm, w, iq, k3);             for (int i=0;i<4;i++) s[i] = u[i]+h*k3[i];
        f(s, vin, w, iq, k4);            for (int i=0;i<4;i++) u[i] += h/6*(k1[i]+2*k2[i]+2*k3[i]+k4[i]);
        xin = vin;
        double v = G*2*VT*u[3] + rb*iq*th(KT*u[3]);
        return converter(v);
    }
    // degenerated output pair, V = 1500 I + 2 VT atanh(I / 800u), as a table
    static double converter(double v) {
        static const Table t; double a = v < 0 ? -v : v, p = a*(1023/2.0); if (p > 1022) p = 1022; int k = (int)p; double r = t.y[k]+(t.y[k+1]-t.y[k])*(p-k); return v < 0 ? -r : r;
    }
    struct Table { double y[1024]; Table() { for (int k=0;k<1024;k++) { double v = k*2.0/1023, lo = 0, hi = 799.9999e-6;
        for (int n=0;n<60;n++) { double m = .5*(lo+hi); if (1500*m+2*VT*std::atanh(m/800e-6) < v) lo = m; else hi = m; } y[k] = .5*(lo+hi); } } };
};
}
