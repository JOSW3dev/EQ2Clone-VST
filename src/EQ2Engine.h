#pragma once

// Motor DSP del clon de Fruity Parametric EQ 2 (modo Standard / IIR).
//
// Reimplementado desde cero a partir de la decompilacion del binario
// original (Ghidra 12.1.4). No contiene codigo ni artwork de Image-Line.
// Funciones de referencia: FUN_006f6a20 (runtime de banda), FUN_006f5fe0
// (diseno de etapas), FUN_005f3600 (coeficientes), FUN_006f8090
// (procesado), FUN_006f6ff0 (setter; gain global en base+0x2064),
// FUN_006f5ee0 (init de sample rate / oversampling 2x por defecto).
//
// Tipos internos: 0 Disabled, 1 Low pass, 2 Band pass, 3 Notch,
// 4 High pass, 5 Allpass (no expuesto), 6 Low shelf, 7 Peaking, 8 High shelf.
// Selector UI (0x756368): Disabled, Low pass, Band pass, High pass,
// Notch, Low shelf, Peaking, High shelf -> interno [0,1,2,4,3,6,7,8].
// Order (0x7563a8..): -3 Steep 8, -2 Steep 6, -1 Steep 4, 0 '2',
// +1 Gentle 4, +2 Gentle 6, +3 Gentle 8. Etapas = abs(order) + 1.

#include <vector>
#include <array>
#include <cmath>
#include <algorithm>

namespace eq2 {

constexpr int kNumBands = 7;

// Nombres del selector de tipo (orden UI).
inline const char* const kTypeNames[8] = {
    "Disabled", "Low pass", "Band pass", "High pass",
    "Notch", "Low shelf", "Peaking", "High shelf" };

// Nombres del selector de pendiente, indexados por order+3.
inline const char* const kOrderNames[7] = {
    "Steep 8", "Steep 6", "Steep 4", "2", "Gentle 4", "Gentle 6", "Gentle 8" };

inline const int kUiToInternal[8] = { 0, 1, 2, 4, 3, 6, 7, 8 };

struct BandParams
{
    double gainDb = 0.0;   // -18..+18
    double freqHz = 1000.0; // 20..20000
    double bwPercent = 38.78; // 0..100 (Q normalizada = bw/100)
    int    typeUI = 6;     // 0..7 (Peaking por defecto)
    int    order = 0;      // -3..+3
};

struct BiquadCoeffs
{
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
};

// Disena una banda: devuelve los coeficientes de cada etapa (orderAbs+1).
// sr debe ser el sample rate efectivo (con oversampling si aplica).
std::vector<BiquadCoeffs> designBand (int internalType, double freqHz,
                                       double qNorm, double gainDb,
                                       int order, double sr);

// Magnitud (dB) de la cascada de una banda a una frecuencia dada.
double bandResponseDb (const std::vector<BiquadCoeffs>& stages, double freq, double sr);

// Respuesta combinada (dB) de las 7 bandas a una frecuencia.
double totalResponseDb (const std::array<BandParams, kNumBands>& bands,
                        double freq, double sr);

// ---------------------------------------------------------------------------
// Biquad Direct-Form I con coeficientes double y estado estereo.
// Equivalente al kernel FUN_005f3e20 (SSE2).
class Biquad
{
public:
    Biquad () = default;
    explicit Biquad (const BiquadCoeffs& c) : coeff (c) {}

    void setCoefficients (const BiquadCoeffs& c) { coeff = c; }
    void reset () { x1 = { 0.0, 0.0 }; x2 = { 0.0, 0.0 }; y1 = { 0.0, 0.0 }; y2 = { 0.0, 0.0 }; }

    void process (float* buf, int numSamples, int channel)
    {
        const double b0 = coeff.b0, b1 = coeff.b1, b2 = coeff.b2;
        const double a1 = coeff.a1, a2 = coeff.a2;
        double cX1 = x1[channel], cX2 = x2[channel];
        double cY1 = y1[channel], cY2 = y2[channel];
        for (int i = 0; i < numSamples; ++i)
        {
            const double x = static_cast<double> (buf[i]);
            const double y = b0 * x + b1 * cX1 + b2 * cX2 - a1 * cY1 - a2 * cY2;
            buf[i] = static_cast<float> (y);
            cX2 = cX1; cX1 = x;
            cY2 = cY1; cY1 = y;
        }
        x1[channel] = cX1; x2[channel] = cX2;
        y1[channel] = cY1; y2[channel] = cY2;
    }

private:
    BiquadCoeffs coeff;
    std::array<double, 2> x1 { 0.0, 0.0 }, x2 { 0.0, 0.0 };
    std::array<double, 2> y1 { 0.0, 0.0 }, y2 { 0.0, 0.0 };
};

// ---------------------------------------------------------------------------
// Banda runtime (equivalente a base+0x384+band*0x1f8).
class Band
{
public:
    void design (const BandParams& p, double sr);
    void process (float* left, float* right, int numSamples);
    bool isActive () const { return countdown != 0; }
    void reset () { for (auto& bq : stages) bq.reset(); }

private:
    std::vector<Biquad> stages;
    int countdown = 0; // >0: fade-out pendiente; -1: activo; 0: inactivo
};

// ---------------------------------------------------------------------------
// Resampler FIR 2x (sinc con ventana de Hamming, 65 taps a 2x).
// El original usa un oversampler polyphase (FUN_006f1a40); aqui se usa un
// FIR de sinc para mantener el motor autocontenido y verificable.
class Resampler2x
{
public:
    Resampler2x ();
    void reset ();

    // Sube de fs a 2*fs: out tiene 2*numSamples.
    void upsample (const float* in, int numSamples, float* out, int channel);
    // Baja de 2*fs a fs: out tiene numSamples (in tiene 2*numSamples).
    void downsample (const float* in, int numSamples2x, float* out, int channel);

    static constexpr int kTaps = 65; // a 2x; retardo = 32 muestras a 2x = 16 a fs

private:
    std::array<double, kTaps> coeffs {};
    // Historial de muestras a 2x (para upsample se insertan ceros).
    std::array<std::array<double, kTaps>, 2> history {};
    std::array<int, 2> historyPos { 0, 0 };
    // Historial independiente por canal para la bajada.
    std::array<std::array<double, kTaps>, 2> downHistory {};
    std::array<int, 2> downPos { 0, 0 };
    std::array<int, 2> downPhase { 0, 0 }; // fase de decimacion por canal
};

// ---------------------------------------------------------------------------
// Motor completo: gain global (pre-EQ, con rampa), oversampling 2x opcional
// y las 7 bandas en cascada.
class EQ2Engine
{
public:
    void prepare (double sampleRate, bool oversample, bool smoothing);
    void setBand (int band, const BandParams& p);
    void setGlobalGainDb (double db);
    void process (float* left, float* right, int numSamples);
    void reset ();

    int getLatencySamples () const { return oversample ? Resampler2x::kTaps / 2 : 0; }

private:
    double sampleRate = 48000.0;
    double processRate = 48000.0;
    bool oversample = true;
    bool smoothing = false;
    std::array<Band, kNumBands> bands;
    std::array<BandParams, kNumBands> params;
    std::array<BandParams, kNumBands> smoothParams;
    double globalGainTarget = 1.0;  // base+0x2064: 10^(dB/20)
    double globalGainCurrent = 1.0; // base+0x2068
    double smoothCoef = 1.0;
    Resampler2x up, down;
    std::vector<float> upBuffer;
};

} // namespace eq2
