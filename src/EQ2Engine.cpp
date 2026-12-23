#include "EQ2Engine.h"

#include <complex>
#include <numeric>

namespace eq2 {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kLn2 = 0.69314718055994530942;
constexpr double kLn10_20 = 0.11512925464970228420; // ln(10)/20 (0x76751c)
constexpr double kWClamp = 3.138451099395752;       // 0x6f6960
constexpr double kWClampPeak = 2.1991147994995117;  // 0x6f6998
constexpr double kSqrt2 = 1.41421356237309504880;

// Tablas de diseno (constantes del binario original, verificadas por
// decompilacion; no son codigo, son datos numericos).
const double kGentleQ[16] = { 1, 1, 1, 1,
    2.63044715, 0.615644455, 1, 1,
    5.16122818, 1.10927105, 0.509867311, 1,
    10.3191233, 1.51443529, 0.694032848, 0.552996695 }; // 0x756228
const double kSteepQ[16] = { 1, 1, 1, 1,
    1.98340166, 0.749214649, 1, 1,
    2.64303994, 1.08151865, 0.694244742, 1,
    3.57645154, 1.14173281, 1.04471076, 0.655118585 }; // 0x756268
const double kPeakFreqOff[16] = { 0, 0, 0, 0,
    -0.25, 0.25, 0, 0,
    -0.475, 0, 0.475, 0,
    -0.775, -0.3, 0.3, 0.775 };                          // 0x7562a8
const double kPeakGainF[4] = { 0.5, 0.32125, 0.2442, 0.214445 }; // 0x7562e8
const double kPeakQMul[16] = { 1, 1, 1, 1,
    1, 1, 1, 1,
    1, 1.57079637, 1, 1,
    1, 1.57079637, 1.57079637, 1 };                       // 0x7562f8
const double kPeakF[4] = { 1.0, 0.5, 1.0 / 3.0, 0.25 };   // 0x756338

BiquadCoeffs makeCoeffs (int t, double A, double alpha, double s, double c)
{
    BiquadCoeffs out;
    switch (t)
    {
        case 1: // Low pass
        {
            const double d = 1.0 / (alpha + 1.0);
            const double b0 = d * (1.0 - c) / 2.0;
            out = { b0, 2.0 * b0, b0, -2.0 * c * d, d * (1.0 - alpha) };
            break;
        }
        case 2: // Band pass (ganancia constante en el pico)
        {
            const double d = 1.0 / (alpha + 1.0);
            out = { d * alpha, 0.0, -d * alpha, -2.0 * c * d, d * (1.0 - alpha) };
            break;
        }
        case 3: // Notch
        {
            const double d = 1.0 / (alpha + 1.0);
            out = { d, -2.0 * c * d, d, -2.0 * c * d, d * (1.0 - alpha) };
            break;
        }
        case 4: // High pass
        {
            const double d = 1.0 / (alpha + 1.0);
            const double b1 = -d * (1.0 + c);
            out = { -b1 / 2.0, b1, -b1 / 2.0, -2.0 * c * d, d * (1.0 - alpha) };
            break;
        }
        case 6: // Low shelf
        {
            const double d2 = (A - 1.0) * c;
            const double tt = alpha * s;
            const double d3 = 1.0 / (A + 1.0 + d2 + tt);
            out = { d3 * A * ((A + 1.0) - d2 + tt),
                    d3 * A * 2.0 * ((A - 1.0) - (A + 1.0) * c),
                    d3 * A * ((A + 1.0) - d2 - tt),
                    d3 * (-2.0) * ((A - 1.0) + (A + 1.0) * c),
                    d3 * ((A + 1.0 + d2) - tt) };
            break;
        }
        case 7: // Peaking
        {
            const double d2 = 1.0 / (alpha / A + 1.0);
            out = { d2 * (alpha * A + 1.0), d2 * (-2.0 * c), d2 * (1.0 - alpha * A),
                    d2 * (-2.0 * c), d2 * (1.0 - alpha / A) };
            break;
        }
        case 8: // High shelf
        {
            const double d2 = (A - 1.0) * c;
            const double tt = alpha * s;
            const double d3 = 1.0 / ((A + 1.0) - d2 + tt);
            out = { d3 * A * ((A + 1.0) + d2 + tt),
                    d3 * A * (-2.0) * ((A - 1.0) + (A + 1.0) * c),
                    d3 * A * ((A + 1.0) + d2 - tt),
                    d3 * 2.0 * ((A - 1.0) - (A + 1.0) * c),
                    d3 * (((A + 1.0) - d2) - tt) };
            break;
        }
        default:
            break;
    }
    return out;
}
} // namespace

std::vector<BiquadCoeffs> designBand (int internalType, double freqHz,
                                       double qNorm, double gainDb,
                                       int order, double sr)
{
    std::vector<BiquadCoeffs> stages;
    if (internalType < 1 || internalType > 8 || internalType == 5)
        return stages; // Disabled / Allpass no expuesto: sin etapas

    const int oa = std::abs (order);
    const bool steep = order < 0;
    const double inv = 1.0 / (oa + 1);
    // qScaleA = 10^-0.15 * sqrt(orderAbs+1); qScaleB = 1/qScaleA.
    const double qScaleA = std::exp (3.0 * kLn10_20) / std::exp (6.0 * kLn10_20)
                           * std::sqrt (static_cast<double> (oa + 1));
    const double qScaleB = 1.0 / qScaleA;

    for (int stage = 0; stage <= oa; ++stage)
    {
        const int idx = oa * 4 + stage;
        double A = 0.0, alpha = 0.0, s = 0.0, c = 0.0;
        if (internalType == 1 || internalType == 4) // LP / HP
        {
            const double w0 = std::min (freqHz * 2.0 * kPi / sr, kWClamp);
            s = std::sin (w0); c = std::cos (w0);
            double q = std::pow (1.0 - qNorm, 3.0) * 9.9 + 0.1;
            if (oa > 0) q = std::pow (q, inv);
            if (steep) q *= kSteepQ[idx];
            alpha = s * kSqrt2 / q;
        }
        else if (internalType == 2 || internalType == 3) // BP / Notch
        {
            const double w0 = std::min (freqHz * 2.0 * kPi / sr, kWClamp);
            s = std::sin (w0); c = std::cos (w0);
            const double qp = (qNorm * 4.9 + 0.1) * (internalType == 2 ? qScaleA : qScaleB);
            alpha = s * std::sinh ((kLn2 / 2.0) * qp * w0 / s);
        }
        else if (internalType == 7) // Peaking
        {
            double w0 = std::min (freqHz * 2.0 * kPi / sr, kWClampPeak);
            s = std::sin (w0); c = std::cos (w0);
            const double qp = qNorm * 4.9 + 0.1;
            double gainStage = 0.0;
            if (oa < 1 || ! steep)
            {
                gainStage = gainDb * inv * 0.5;
                alpha = s * std::sinh ((kLn2 / 2.0) * qp * w0 / s);
            }
            else // Rama especial: offsets de frecuencia y Q por etapa
            {
                const double f = kPeakF[oa];
                const double fStage = freqHz * std::exp (kPeakFreqOff[idx] * qp * f * kLn2);
                const double qEff = qp * f * kPeakQMul[idx];
                double gf = kPeakGainF[oa];
                if (oa == 1) gf -= (qEff - 1.0) * 0.01;
                gainStage = gainDb * gf;
                w0 = std::min (fStage * 2.0 * kPi / sr, kWClampPeak);
                s = std::sin (w0); c = std::cos (w0);
                alpha = s * std::sinh ((kLn2 / 2.0) * qEff * w0 / s);
            }
            A = std::exp (gainStage * kLn10_20);
        }
        else if (internalType == 6 || internalType == 8) // Shelves
        {
            const double w0 = std::min (freqHz * 2.0 * kPi / sr, kWClamp);
            s = std::sin (w0); c = std::cos (w0);
            A = std::exp (gainDb * inv * 0.5 * kLn10_20);
            double q = (1.0 - qNorm) * 1.7192982456140353 + 1.0 / 3.0;
            if (steep) q *= kGentleQ[idx];
            alpha = std::sqrt (A) * std::sqrt ((A + 1.0 / A) * (1.0 / q - 1.0) + 2.0);
        }
        stages.push_back (makeCoeffs (internalType, A, alpha, s, c));
    }
    return stages;
}

double bandResponseDb (const std::vector<BiquadCoeffs>& stages, double freq, double sr)
{
    const double w = 2.0 * kPi * freq / sr;
    const std::complex<double> z = std::exp (-std::complex<double> (0.0, w));
    std::complex<double> h (1.0, 0.0);
    for (const auto& st : stages)
        h *= (st.b0 + st.b1 * z + st.b2 * z * z) / (1.0 + st.a1 * z + st.a2 * z * z);
    return 20.0 * std::log10 (std::abs (h) + 1e-300);
}

double totalResponseDb (const std::array<BandParams, kNumBands>& bands, double freq, double sr)
{
    double total = 0.0;
    for (const auto& p : bands)
    {
        const int t = kUiToInternal[std::clamp (p.typeUI, 0, 7)];
        if (t < 1 || t > 8 || t == 5) continue;
        total += bandResponseDb (designBand (t, p.freqHz, p.bwPercent / 100.0,
                                             p.gainDb, p.order, sr), freq, sr);
    }
    return total;
}

void Band::design (const BandParams& p, double sr)
{
    const int t = kUiToInternal[std::clamp (p.typeUI, 0, 7)];
    const double gainDb = p.gainDb;
    if (t < 1)
    {
        stages.clear ();
        countdown = 0; // Disabled
        return;
    }
    if (t < 6)
        countdown = -1; // LP/BP/Notch/HP: siempre activos
    else if (gainDb == 0.0)
        countdown = static_cast<int> (sr / 5.0); // fade-out de 200 ms
    else
        countdown = -1;

    auto coeffs = designBand (t, p.freqHz, p.bwPercent / 100.0, gainDb, p.order, sr);
    // Preserva el estado de los biquads si el numero de etapas no cambia:
    // el original solo reescribe coeficientes (FUN_006f5fe0), no el estado.
    if (stages.size () == coeffs.size ())
    {
        for (size_t i = 0; i < coeffs.size (); ++i)
            stages[i].setCoefficients (coeffs[i]);
    }
    else
    {
        stages.clear ();
        stages.reserve (coeffs.size ());
        for (const auto& c : coeffs) stages.emplace_back (c);
    }
}

void Band::process (float* left, float* right, int numSamples)
{
    if (countdown != 0)
    {
        for (auto& bq : stages)
        {
            bq.process (left, numSamples, 0);
            bq.process (right, numSamples, 1);
        }
    }
    if (countdown > 0)
    {
        countdown -= numSamples;
        if (countdown < 1)
        {
            countdown = 0;
            for (auto& bq : stages) bq.reset ();
        }
    }
}

Resampler2x::Resampler2x ()
{
    // Sinc de corte en fs/4 (a 2x: 0.25 ciclos/muestra) con Hamming.
    const double fc = 0.25;
    for (int n = 0; n < kTaps; ++n)
    {
        const double m = static_cast<double> (n) - (kTaps - 1) / 2.0;
        double v = (m == 0.0) ? 2.0 * fc : std::sin (2.0 * 3.14159265358979323846 * fc * m)
                                             / (3.14159265358979323846 * m);
        const double win = 0.54 - 0.46 * std::cos (2.0 * 3.14159265358979323846
                                                   * static_cast<double> (n) / (kTaps - 1));
        coeffs[n] = v * win;
    }
    const double sum = std::accumulate (coeffs.begin (), coeffs.end (), 0.0);
    for (auto& v : coeffs) v /= sum; // ganancia unitaria a DC
    reset ();
}

void Resampler2x::reset ()
{
    for (auto& h : history) h.fill (0.0);
    historyPos = { 0, 0 };
    for (auto& h : downHistory) h.fill (0.0);
    downPos = { 0, 0 };
    downPhase = { 0, 0 };
}

void Resampler2x::upsample (const float* in, int numSamples, float* out, int channel)
{
    auto& hist = history[channel];
    int& pos = historyPos[channel];
    // Cada muestra de entrada genera 2 de salida (la segunda con cero intercalado).
    for (int i = 0; i < numSamples; ++i)
    {
        for (int half = 0; half < 2; ++half)
        {
            hist[pos] = (half == 0) ? static_cast<double> (in[i]) : 0.0;
            pos = (pos + 1) % kTaps;
            double acc = 0.0;
            int idx = pos;
            for (int k = 0; k < kTaps; ++k)
            {
                idx = (idx - 1 + kTaps) % kTaps;
                acc += coeffs[k] * hist[idx];
            }
            out[2 * i + half] = static_cast<float> (acc);
        }
    }
}

void Resampler2x::downsample (const float* in, int numSamples2x, float* out, int channel)
{
    auto& hist = downHistory[channel];
    int& pos = downPos[channel];
    int& phase = downPhase[channel];
    int outIdx = 0;
    for (int i = 0; i < numSamples2x; ++i)
    {
        hist[pos] = static_cast<double> (in[i]);
        pos = (pos + 1) % kTaps;
        if (phase == 0)
        {
            double acc = 0.0;
            int idx = pos;
            for (int k = 0; k < kTaps; ++k)
            {
                idx = (idx - 1 + kTaps) % kTaps;
                acc += coeffs[k] * hist[idx];
            }
            out[outIdx++] = static_cast<float> (acc);
        }
        phase ^= 1;
    }
}

void EQ2Engine::prepare (double sampleRateIn, bool oversampleIn, bool smoothingIn)
{
    sampleRate = sampleRateIn;
    oversample = oversampleIn;
    smoothing = smoothingIn;
    processRate = oversample ? sampleRate * 2.0 : sampleRate;
    // Coeficiente de suavizado: 1 - 0.1^(1/(t*sr)) con t = 10 ms
    // (equivalente a FUN_006f9830(t, 0.9, sr) del original).
    smoothCoef = 1.0 - std::pow (0.1, 1.0 / (0.01 * sampleRate));
    reset ();
    for (int b = 0; b < kNumBands; ++b)
        bands[b].design (params[b], processRate);
}

void EQ2Engine::setBand (int band, const BandParams& p)
{
    if (band < 0 || band >= kNumBands) return;
    // Sin suavizado, saltar rediseno si los parametros no cambiaron.
    if (! smoothing && p.gainDb == params[band].gainDb && p.freqHz == params[band].freqHz
        && p.bwPercent == params[band].bwPercent && p.typeUI == params[band].typeUI
        && p.order == params[band].order)
        return;
    params[band] = p;
    // Con suavizado activado, el rediseno ocurre en process() a traves de
    // smoothParams (equivalente a la cola FUN_006f9990/FUN_006f9aa0).
    if (! smoothing)
        bands[band].design (p, processRate);
}

void EQ2Engine::setGlobalGainDb (double db)
{
    globalGainTarget = std::pow (10.0, db / 20.0);
}

void EQ2Engine::reset ()
{
    for (auto& b : bands) b.reset ();
    up.reset ();
    down.reset ();
    globalGainCurrent = globalGainTarget;
    smoothParams = params;
}

void EQ2Engine::process (float* left, float* right, int numSamples)
{
    // 1) Gain global pre-EQ (base+0x2064/0x2068), rampa lineal por bloque.
    const double gainStart = globalGainCurrent;
    const double gainStep = (globalGainTarget - gainStart) / static_cast<double> (numSamples);
    for (int i = 0; i < numSamples; ++i)
    {
        const double g = gainStart + gainStep * i;
        left[i] = static_cast<float> (static_cast<double> (left[i]) * g);
        right[i] = static_cast<float> (static_cast<double> (right[i]) * g);
    }
    globalGainCurrent = globalGainTarget;

    if (smoothing)
        for (int b = 0; b < kNumBands; ++b)
        {
            auto& sp = smoothParams[b];
            sp.gainDb += (params[b].gainDb - sp.gainDb) * smoothCoef;
            sp.freqHz += (params[b].freqHz - sp.freqHz) * smoothCoef;
            sp.bwPercent += (params[b].bwPercent - sp.bwPercent) * smoothCoef;
            sp.typeUI = params[b].typeUI; // tipo y order: inmediatos
            sp.order = params[b].order;
            bands[b].design (sp, processRate);
        }

    if (! oversample)
    {
        for (auto& b : bands) b.process (left, right, numSamples);
        return;
    }

    // upL y upR ocupan 2*numSamples floats cada uno: total 4*numSamples.
    upBuffer.resize (static_cast<size_t> (numSamples) * 4);
    float* upL = upBuffer.data ();
    float* upR = upBuffer.data () + numSamples * 2;
    up.upsample (left, numSamples, upL, 0);
    up.upsample (right, numSamples, upR, 1);
    for (auto& b : bands) b.process (upL, upR, numSamples * 2);
    down.downsample (upL, numSamples * 2, left, 0);
    down.downsample (upR, numSamples * 2, right, 1);
}

} // namespace eq2
