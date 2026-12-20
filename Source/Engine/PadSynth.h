// MDS - gerador de pads em camadas (Auto-PAD)
//
// Tecnica: sintese "PADsynth" (algoritmo publico de Paul Nasca): cada harmonico de cada nota e espalhado em uma
// banda estreita de frequencias com fases aleatorias; a transformada inversa gera uma tabela que se repete sem emenda e
// soa como um coro de centenas de vozes levemente desafinadas. Aqui cada preset empilha varias camadas
// (corpo, cordas, brilho em oitava/quinta acima, ar) em um acorde aberto (fundamental, quinta, oitavas) e a
// reproducao ainda tem dois leitores em contrafase, filtro com movimento lento e reverb.
#pragma once
#include "Model.h"
#include <complex>
#include <cmath>

namespace bt
{
namespace padsynth
{
#if JUCE_ANDROID
constexpr int tableBits = 17;
#else
constexpr int tableBits = 18;
#endif
constexpr int tableSize = 1 << tableBits;
constexpr int tableMask = tableSize - 1;

struct Layer
{
    float semi;        // deslocamento em semitons sobre cada nota do acorde (0 = no tom, 12 = oitava acima)
    float level;       // volume relativo
    int   harmonics;   // quantidade de harmonicos
    float rolloff;     // amplitude do harmonico n = 1 / n^rolloff (maior = mais escuro)
    float bwCents;     // largura de banda de cada harmonico em centesimos de semitom (maior = coro mais largo)
    float bwScale;     // a largura cresce com o harmonico (n^bwScale)
};

struct Preset
{
    const char* name;
    std::vector<std::pair<int, float>> chord;   // (semitons a partir do tom em C2, peso)
    std::vector<Layer> layers;
    float air;                                   // ruido filtrado de alta frequencia (0 = nenhum)
    float cutLow, cutHigh, cutRate;              // filtro passa-baixa: faixa (Hz) e velocidade do movimento (Hz)
    float xfadeRate;                             // velocidade da troca entre os dois leitores (Hz)
    float room, damp, wet, width;                // reverb
};

inline const std::vector<Preset>& presets()
{
    static const std::vector<Preset> p
    {
        { "Et\xc3\xa9reo", { { 0, 1.0f }, { 7, 0.85f }, { 12, 0.7f }, { 19, 0.4f } },
          { { 0, 1.0f, 28, 1.25f, 55.0f, 0.35f }, { 12, 0.35f, 14, 1.4f, 90.0f, 0.3f } },
          0.10f, 1400.0f, 4200.0f, 0.045f, 0.035f, 0.88f, 0.35f, 0.38f, 1.0f },
        { "Quente", { { -12, 0.6f }, { 0, 1.0f }, { 7, 0.8f }, { 12, 0.45f } },
          { { 0, 1.0f, 18, 1.9f, 38.0f, 0.25f } },
          0.0f, 700.0f, 1900.0f, 0.04f, 0.03f, 0.75f, 0.55f, 0.22f, 0.9f },
        { "Cordas", { { 0, 1.0f }, { 7, 0.8f }, { 12, 0.9f }, { 16, 0.25f } },
          { { 0, 1.0f, 40, 1.0f, 14.0f, 0.2f }, { 0, 0.5f, 24, 1.3f, 36.0f, 0.4f } },
          0.03f, 1800.0f, 5200.0f, 0.06f, 0.05f, 0.7f, 0.4f, 0.28f, 1.0f },
        { "Shimmer", { { 0, 1.0f }, { 7, 0.9f }, { 12, 0.8f } },
          { { 0, 0.9f, 24, 1.3f, 60.0f, 0.35f }, { 12, 0.55f, 16, 1.2f, 100.0f, 0.3f }, { 19, 0.4f, 10, 1.2f, 120.0f, 0.3f } },
          0.16f, 2200.0f, 7000.0f, 0.05f, 0.03f, 0.93f, 0.3f, 0.5f, 1.0f },
        { "Puro", { { 0, 1.0f }, { 7, 0.7f } },
          { { 0, 1.0f, 8, 2.6f, 26.0f, 0.2f } },
          0.0f, 500.0f, 1100.0f, 0.03f, 0.025f, 0.6f, 0.6f, 0.12f, 0.8f }
    };
    return p;
}
inline int numPresets() { return (int) presets().size(); }
inline juce::String presetName (int i) { return juce::String::fromUTF8 (presets()[(size_t) juce::jlimit (0, numPresets() - 1, i)].name); }

// FFT complexa radix-2 no lugar (inversa, sem escala)
inline void fftInverse (std::vector<std::complex<double>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = 2.0 * juce::MathConstants<double>::pi / (double) len;
        const std::complex<double> wl (std::cos (ang), std::sin (ang));
        for (size_t i = 0; i < n; i += len)
        {
            std::complex<double> w (1.0, 0.0);
            for (size_t k = 0; k < len / 2; ++k)
            {
                const auto u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v; a[i + k + len / 2] = u - v;
                w *= wl;
            }
        }
    }
}

// Uma tabela (um canal) de um tom
inline std::vector<float> makeTable (const Preset& p, int key, double sr, uint32_t seed)
{
    const int N = tableSize;
    std::vector<double> amp ((size_t) N / 2, 0.0);
    const double root = 65.406 * std::pow (2.0, key / 12.0);           // C2 + tom
    const double fMax = juce::jmin (sr * 0.45, 15000.0);
    for (auto& note : p.chord)
    {
        const double fn = root * std::pow (2.0, note.first / 12.0);
        for (auto& L : p.layers)
        {
            const double f1 = fn * std::pow (2.0, L.semi / 12.0);
            for (int nh = 1; nh <= L.harmonics; ++nh)
            {
                const double f = f1 * nh;
                if (f > fMax) break;
                const double A = (double) note.second * L.level / std::pow ((double) nh, (double) L.rolloff);
                const double bwHz = (std::pow (2.0, L.bwCents / 1200.0) - 1.0) * f1 * std::pow ((double) nh, (double) L.bwScale);
                const double bwi = juce::jmax (bwHz / (2.0 * sr), 1.5 / (double) N);
                const double fi = f / sr;
                const int lo = juce::jmax (1, (int) ((fi - 3.9 * bwi) * N)), hi = juce::jmin (N / 2 - 1, (int) ((fi + 3.9 * bwi) * N) + 1);
                for (int i = lo; i <= hi; ++i)
                {
                    const double x = ((double) i / (double) N - fi) / bwi;
                    amp[(size_t) i] += std::exp (-x * x) / bwi * A;
                }
            }
        }
    }
    uint32_t st = seed;
    auto rnd = [&st] { st = st * 1664525u + 1013904223u; return (double) ((st >> 8) & 0xffffff) / 16777216.0; };
    if (p.air > 0.0f)
    {
        double e = 0.0; for (double v : amp) e += v * v;
        const int lo = (int) (2500.0 / sr * N), hi = juce::jmin (N / 2 - 1, (int) (9500.0 / sr * N));
        const double per = std::sqrt ((double) p.air * p.air * e / (double) juce::jmax (1, hi - lo));
        for (int i = lo; i < hi; ++i)
        {
            const double edge = juce::jmin (1.0, juce::jmin ((double) (i - lo), (double) (hi - i)) / (0.12 * (hi - lo)));   // bordas suaves
            amp[(size_t) i] += per * edge * (0.4 + 1.2 * rnd());
        }
    }
    std::vector<std::complex<double>> X ((size_t) N, { 0.0, 0.0 });
    for (int i = 1; i < N / 2; ++i)
    {
        const double ph = 2.0 * juce::MathConstants<double>::pi * rnd();
        const std::complex<double> c = std::polar (amp[(size_t) i], ph);
        X[(size_t) i] = c; X[(size_t) (N - i)] = std::conj (c);
    }
    fftInverse (X);
    std::vector<float> t ((size_t) N);
    double e = 0.0, pk = 0.0;
    for (int i = 0; i < N; ++i) { const double v = X[(size_t) i].real(); e += v * v; pk = juce::jmax (pk, std::abs (v)); }
    const double rms = std::sqrt (e / N);
    double g = rms > 0.0 ? 0.14 / rms : 0.0;
    if (pk * g > 0.9) g = 0.9 / pk;
    for (int i = 0; i < N; ++i) t[(size_t) i] = (float) (X[(size_t) i].real() * g);
    return t;
}

struct Tables
{
    int preset = 0; double sr = 0;
    std::vector<float> t[12][2];   // [tom][canal L/R]
};

inline std::shared_ptr<const Tables> buildTables (int preset, double sr)
{
    auto T = std::make_shared<Tables>();
    T->preset = preset; T->sr = sr;
    const auto& p = presets()[(size_t) juce::jlimit (0, numPresets() - 1, preset)];
    for (int k = 0; k < 12; ++k)
        for (int c = 0; c < 2; ++c)
            T->t[k][c] = makeTable (p, k, sr, 2166136261u + (uint32_t) (k * 7919 + c * 104729 + preset * 31));
    return T;
}

// Leitor do pad de um tom: dois leitores defasados com troca lenta + filtro com movimento
struct Player
{
    int key = -1;
    float gain = 0, target = 0;
    double posA = 0, posB = (double) tableSize * 0.37;
    double lfoX = 0, lfoF = 0;
    float lp1[2] {}, lp2[2] {};

    bool silent() const { return gain < 1.0e-5f && target <= 0.0f; }
    void setKey (int k) { key = k; }

    // soma estereo em L e R
    void render (float* L, float* R, int n, double sr, float fadeSeconds, const Tables& T, const Preset& P)
    {
        if (key < 0 || key > 11) return;
        const double twoPi = juce::MathConstants<double>::twoPi;
        const float step = 1.0f / (fadeSeconds * (float) sr);
        const float* a[2] = { T.t[key][0].data(), T.t[key][1].data() };
        // coeficientes do bloco
        lfoX += twoPi * P.xfadeRate * n / sr; if (lfoX > twoPi) lfoX -= twoPi;
        lfoF += twoPi * P.cutRate * n / sr;   if (lfoF > twoPi) lfoF -= twoPi;
        const double th = 0.5 * juce::MathConstants<double>::halfPi * 2.0 * (0.5 + 0.5 * std::sin (lfoX));   // 0..pi/2
        const float gA = (float) std::cos (th), gB = (float) std::sin (th);
        const double fc = P.cutLow + (P.cutHigh - P.cutLow) * (0.5 + 0.5 * std::sin (lfoF));
        const float al = (float) (1.0 - std::exp (-twoPi * fc / sr));
        int ia = (int) posA & tableMask, ib = (int) posB & tableMask;
        for (int i = 0; i < n; ++i)
        {
            if (gain < target) gain = juce::jmin (target, gain + step); else if (gain > target) gain = juce::jmax (target, gain - step);
            const float g = gain * gain;
            const int ja = (ia + i) & tableMask, jb = (ib + i) & tableMask;
            for (int c = 0; c < 2; ++c)
            {
                const float x = a[c][ja] * gA + a[c][jb] * gB;
                lp1[c] += al * (x - lp1[c]);
                lp2[c] += al * (lp1[c] - lp2[c]);
                (c == 0 ? L : R)[i] += lp2[c] * g;
            }
        }
        posA += n; posB += n;
        if (posA >= tableSize) posA -= tableSize;
        if (posB >= tableSize) posB -= tableSize;
    }
};
}
}
