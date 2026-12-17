#pragma once
#include <cmath>
#include <cstdint>
#include <vector>
#include <algorithm>

namespace angel
{
constexpr double kPi = 3.14159265358979323846;

inline float dbToGain (float db)   { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g)    { return 20.0f * std::log10 (std::max (g, 1.0e-9f)); }
inline float clampf (float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

//==============================================================================
// RBJ biquad, transposed direct form II
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

    void reset() { z1 = z2 = 0; }

    inline float process (float x)
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }

    void set (double B0, double B1, double B2, double A0, double A1, double A2)
    {
        const double n = 1.0 / A0;
        b0 = (float) (B0 * n); b1 = (float) (B1 * n); b2 = (float) (B2 * n);
        a1 = (float) (A1 * n); a2 = (float) (A2 * n);
    }

    static double limitF (double sr, double f) { return std::min (std::max (f, 10.0), sr * 0.45); }

    void setPeaking (double sr, double f, double q, double gainDb)
    {
        f = limitF (sr, f);
        const double A = std::pow (10.0, gainDb / 40.0), w = 2.0 * kPi * f / sr;
        const double c = std::cos (w), al = std::sin (w) / (2.0 * q);
        set (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    void setLowShelf (double sr, double f, double q, double gainDb)
    {
        f = limitF (sr, f);
        const double A = std::pow (10.0, gainDb / 40.0), w = 2.0 * kPi * f / sr;
        const double c = std::cos (w), al = std::sin (w) / (2.0 * q), be = 2.0 * std::sqrt (A) * al;
        set (A * ((A + 1) - (A - 1) * c + be), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - be),
             (A + 1) + (A - 1) * c + be, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - be);
    }
    void setHighShelf (double sr, double f, double q, double gainDb)
    {
        f = limitF (sr, f);
        const double A = std::pow (10.0, gainDb / 40.0), w = 2.0 * kPi * f / sr;
        const double c = std::cos (w), al = std::sin (w) / (2.0 * q), be = 2.0 * std::sqrt (A) * al;
        set (A * ((A + 1) + (A - 1) * c + be), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - be),
             (A + 1) - (A - 1) * c + be, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - be);
    }
    void setHighPass (double sr, double f, double q)
    {
        f = limitF (sr, f);
        const double w = 2.0 * kPi * f / sr, c = std::cos (w), al = std::sin (w) / (2.0 * q);
        set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void setLowPass (double sr, double f, double q)
    {
        f = limitF (sr, f);
        const double w = 2.0 * kPi * f / sr, c = std::cos (w), al = std::sin (w) / (2.0 * q);
        set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void setBandPass (double sr, double f, double q)
    {
        f = limitF (sr, f);
        const double w = 2.0 * kPi * f / sr, c = std::cos (w), al = std::sin (w) / (2.0 * q);
        set (al, 0, -al, 1 + al, -2 * c, 1 - al);
    }
};

//==============================================================================
// Power-of-two circular delay line
class DelayLine
{
public:
    void prepare (int maxSamples)
    {
        int n = 16;
        while (n < maxSamples + 8) n <<= 1;
        buf.assign ((size_t) n, 0.0f);
        mask = n - 1;
        pos = 0;
    }
    void clear() { std::fill (buf.begin(), buf.end(), 0.0f); }
    inline void write (float x) { buf[(size_t) pos] = x; pos = (pos + 1) & mask; }

    // d = delay in samples (>= 1)
    inline float readLinear (float d) const
    {
        const int i = (int) d; const float f = d - (float) i;
        const float a = buf[(size_t) ((pos - 1 - i) & mask)];
        const float b = buf[(size_t) ((pos - 2 - i) & mask)];
        return a + f * (b - a);
    }
    inline float readCubic (float d) const
    {
        const int i = (int) d; const float t = d - (float) i;
        const float ym1 = buf[(size_t) ((pos - i)     & mask)];
        const float y0  = buf[(size_t) ((pos - 1 - i) & mask)];
        const float y1  = buf[(size_t) ((pos - 2 - i) & mask)];
        const float y2  = buf[(size_t) ((pos - 3 - i) & mask)];
        const float c0 = y0, c1 = 0.5f * (y1 - ym1);
        const float c2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2;
        const float c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
        return ((c3 * t + c2) * t + c1) * t + c0;
    }
private:
    std::vector<float> buf;
    int mask = 15, pos = 0;
};

//==============================================================================
struct Allpass
{
    std::vector<float> buf; int idx = 0; float g = 0.5f;
    void prepare (int n, float gain) { buf.assign ((size_t) std::max (1, n), 0.0f); idx = 0; g = gain; }
    inline float process (float x)
    {
        const float d = buf[(size_t) idx];
        const float v = x + g * d;
        buf[(size_t) idx] = v;
        if (++idx >= (int) buf.size()) idx = 0;
        return d - g * v;
    }
    void clear() { std::fill (buf.begin(), buf.end(), 0.0f); }
};

//==============================================================================
// Linear ramp towards a target (used for click-free switching)
struct Ramp
{
    float v = 0.0f, step = 0.001f;
    void prepare (double sr, float ms = 15.0f) { step = (float) (1.0 / (sr * ms * 0.001)); }
    inline float next (float target)
    {
        if (v < target) v = std::min (target, v + step);
        else if (v > target) v = std::max (target, v - step);
        return v;
    }
};

// Catmull-Rom interpolation of a linear buffer
template <typename Buf>
inline float cubicAt (const Buf& b, size_t mask, double pos)
{
    const int64_t i = (int64_t) std::floor (pos);
    const float t = (float) (pos - (double) i);
    const float ym1 = b[(size_t) (i - 1) & mask], y0 = b[(size_t) i & mask];
    const float y1 = b[(size_t) (i + 1) & mask],  y2 = b[(size_t) (i + 2) & mask];
    const float c1 = 0.5f * (y1 - ym1);
    const float c2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2;
    const float c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
    return ((c3 * t + c2) * t + c1) * t + y0;
}
} // namespace angel
