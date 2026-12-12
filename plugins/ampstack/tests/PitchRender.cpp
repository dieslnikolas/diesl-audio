// AMPSTACK_PITCH_RENDER=<folder>: renders the pitch shifter candidates from a guitar DI into WAV files for
// listening (A/B), and prints the measurements they are judged by. AMPSTACK_PITCH_DI=<wav> picks the DI,
// AMPSTACK_PITCH_REFS=<wav;wav;...> adds other renders (octave down) to the measurements. Not a test: it
// does nothing without the variable.

#include "TestFramework.h"

#include "shared/core/PitchDetector.h"
#include "shared/modules/pitch/PitchShifter.h"
#include "StretchShifter.h"
#include "shared/core/Biquad.h"

#include <chrono>
#include <cstdio>

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>

using namespace ampstack;
using namespace diesl;
using namespace test;
using diesl::Biquad;

namespace
{
constexpr double sr = 48000.0;

std::vector<float> loadMono (const juce::File& file)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr)
        return {};
    juce::AudioBuffer<float> buf ((int) reader->numChannels, (int) reader->lengthInSamples);
    reader->read (&buf, 0, buf.getNumSamples(), 0, true, true);
    std::vector<float> v ((size_t) buf.getNumSamples(), 0.0f);
    for (int c = 0; c < buf.getNumChannels(); ++c)
        for (int i = 0; i < buf.getNumSamples(); ++i)
            v[(size_t) i] += buf.getSample (c, i) / (float) buf.getNumChannels();
    return v;
}

void writeWav (const juce::File& file, const std::vector<float>& v)
{
    file.deleteFile();
    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (file);
    juce::WavAudioFormat wav;
    auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions {}.withSampleRate (sr).withNumChannels (1).withBitsPerSample (24));
    if (writer == nullptr)
        return;
    const float* chans[] = { v.data() };
    writer->writeFromFloatArrays (chans, 1, (int) v.size());
}

struct Candidate
{
    std::string name;
    // Processes the whole signal in host-sized blocks (wet only), returns the latency reported to the host.
    std::function<int (std::vector<float>&, float)> run;
};

// --- measurements ---------------------------------------------------------------------------------------

std::vector<float> envelope (const std::vector<float>& x, int hop, int window)
{
    std::vector<float> e;
    for (int i = 0; i + window <= (int) x.size(); i += hop)
        e.push_back (rms (x.data() + i, window));
    return e;
}

// Delay of y against x in samples (1 ms resolution), from the cross-correlation of their envelopes.
int alignment (const std::vector<float>& x, const std::vector<float>& y)
{
    const int hop = 48;
    const auto ex = envelope (x, hop, 96), ey = envelope (y, hop, 96);
    int best = 0;
    double bestScore = -1.0;
    for (int lag = 0; lag < 250; ++lag)
    {
        double s = 0.0, a = 0.0, b = 0.0;
        for (size_t i = 0; i + (size_t) lag < ey.size() && i < ex.size(); ++i)
        {
            s += ex[i] * ey[i + (size_t) lag];
            a += ex[i] * ex[i];
            b += ey[i + (size_t) lag] * ey[i + (size_t) lag];
        }
        const double score = s / std::sqrt (a * b + 1.0e-20);
        if (score > bestScore)
        {
            bestScore = score;
            best = lag;
        }
    }
    return best * hop;
}

struct Metrics
{
    int latency = 0;
    double inTune = 0, octaveOff = 0, cents = 0, pitchWarble = 0, levelWarble = 0, attack = 0, hnr = 0;
};

double median (std::vector<double> v)
{
    if (v.empty())
        return 0.0;
    std::sort (v.begin(), v.end());
    return v[v.size() / 2];
}

// Harmonic-to-rest ratio (dB) of y around `centre`: energy within a quarter of the spacing of the partials
// `partials` (Hz) against everything else from 30 Hz to 4 kHz.
double harmonicRatio (const std::vector<float>& y, int centre, const std::vector<double>& partials, double width)
{
    constexpr int order = 13, size = 1 << order;
    if (centre - size / 2 < 0 || centre + size / 2 > (int) y.size())
        return 0.0;
    static juce::dsp::FFT fft (order);
    std::vector<float> buf (2 * size, 0.0f);
    for (int i = 0; i < size; ++i)
        buf[(size_t) i] = y[(size_t) (centre - size / 2 + i)] * (float) (0.5 - 0.5 * std::cos (2.0 * std::numbers::pi * i / (size - 1)));
    fft.performFrequencyOnlyForwardTransform (buf.data());
    double harm = 0.0, rest = 0.0;
    for (int b = 1; b < size / 2; ++b)
    {
        const double f = b * sr / size;
        if (f < 30.0 || f > 4000.0)
            continue;
        const double e = (double) buf[(size_t) b] * buf[(size_t) b];
        bool near = false;
        for (double p : partials)
            if (std::abs (f - p) <= std::max (width * p, 1.6 * sr / size))
            {
                near = true;
                break;
            }
        (near ? harm : rest) += e;
    }
    return 10.0 * std::log10 ((harm + 1.0e-20) / (rest + 1.0e-20));
}

Metrics measure (const std::vector<float>& x, const std::vector<float>& yRaw, double ratio)
{
    Metrics m;
    m.latency = alignment (x, yRaw);
    std::vector<float> y (yRaw.begin() + std::min ((size_t) m.latency, yRaw.size()), yRaw.end());
    y.resize (x.size(), 0.0f);

    PitchDetector detector;
    const int win = 4800, hop = 960;
    struct Frame { double fin = 0, fout = 0; float lin = 0, lout = 0; };
    std::vector<Frame> frames;
    for (int i = 0; i + win <= (int) x.size(); i += hop)
    {
        Frame f;
        f.lin = rms (x.data() + i + win / 2 - 1200, 2400);
        f.lout = rms (y.data() + i + win / 2 - 1200, 2400);
        if (db (f.lin) > -45.0f)
        {
            f.fin = detector.detect (x.data() + i, win, sr);
            f.fout = detector.detect (y.data() + i, win, sr);
        }
        frames.push_back (f);
    }
    auto cents = [] (double a, double b) { return 1200.0 * std::log2 (a / b); };
    int stable = 0, tuned = 0, octave = 0;
    std::vector<double> errors, steps, levelSteps, ratios;
    for (size_t k = 1; k + 1 < frames.size(); ++k)
    {
        const auto& f = frames[k];
        if (f.fin <= 0 || frames[k - 1].fin <= 0 || frames[k + 1].fin <= 0
            || std::abs (cents (frames[k - 1].fin, f.fin)) > 15 || std::abs (cents (frames[k + 1].fin, f.fin)) > 15)
            continue;
        ++stable;
        const double err = f.fout > 0 ? cents (f.fout, f.fin * ratio) : 9999.0;
        if (std::abs (err) < 30.0)
        {
            ++tuned;
            errors.push_back (std::abs (err));
            const auto& prev = frames[k - 1];
            const double prevErr = prev.fout > 0 ? cents (prev.fout, prev.fin * ratio) : 9999.0;
            if (std::abs (prevErr) < 30.0)
            {
                steps.push_back (err - prevErr);
                levelSteps.push_back ((db (f.lout) - db (prev.lout)) - (db (f.lin) - db (prev.lin)));
            }
        }
        else if (std::abs (std::abs (err) - 1200.0) < 30.0)
            ++octave;
        if (k % 4 == 0)
        {
            std::vector<double> partials;
            for (int h = 1; h * f.fin * ratio < 4000.0; ++h)
                partials.push_back (h * f.fin * ratio);
            ratios.push_back (harmonicRatio (y, (int) k * hop + win / 2, partials, 0.25 * ratio / std::max (1.0, ratio)));
        }
    }
    auto rmsOf = [] (const std::vector<double>& v)
    {
        double s = 0.0;
        for (double a : v)
            s += a * a;
        return v.empty() ? 0.0 : std::sqrt (s / (double) v.size());
    };
    m.inTune = stable > 0 ? 100.0 * tuned / stable : 0.0;
    m.octaveOff = stable > 0 ? 100.0 * octave / stable : 0.0;
    m.cents = median (errors);
    m.pitchWarble = rmsOf (steps) / std::sqrt (2.0);
    m.levelWarble = rmsOf (levelSteps);
    m.hnr = median (ratios);

    // Pick attacks: a jump of 12 dB in a 3 ms envelope. Rise = from 10 ms before the attack to half the peak
    // of the next 80 ms; reported is how much later the output gets there than the input.
    const auto ex = envelope (x, 48, 144), ey = envelope (y, 48, 144);
    std::vector<double> late;
    for (int t = 30; t + 80 < (int) ex.size(); ++t)
    {
        float before = 0.0f;
        for (int b = t - 30; b < t - 10; ++b)
            before = std::max (before, ex[(size_t) b]);
        if (ex[(size_t) t] < 4.0f * before || db (ex[(size_t) t]) < -40.0f)
            continue;
        auto rise = [t] (const std::vector<float>& e)
        {
            float peak = 0.0f;
            for (int b = t; b < t + 80; ++b)
                peak = std::max (peak, e[(size_t) b]);
            for (int b = t - 10; b < t + 80; ++b)
                if (e[(size_t) b] >= 0.5f * peak)
                    return (double) (b - t);
            return 80.0;
        };
        late.push_back (rise (ey) - rise (ex));
        t += 150;
    }
    m.attack = median (late);
    return m;
}

// Plucked power chords (E5, A5, D5 with an octave on top), 2 s each: the partials of a chord shifted by
// `ratio` against everything else, and the level warble on the decay.
std::pair<double, double> chordQuality (const Candidate& c, float semitones)
{
    const double roots[] { 82.41, 110.0, 146.83 };
    const int len = (int) (2.0 * sr);
    std::vector<float> x ((size_t) len * 3, 0.0f);
    juce::Random rng (7);
    for (int n = 0; n < 3; ++n)
        for (double f0 : { roots[n], roots[n] * 1.4983, roots[n] * 2.0 })
            for (int h = 1; h <= 20 && h * f0 < 5000.0; ++h)
            {
                const double ph = rng.nextDouble() * 6.283, a = 0.08 / h, decay = 1.2 + 2.0 / h;
                for (int i = 0; i < len; ++i)
                    x[(size_t) (n * len + i)] += (float) (a * std::exp (-i / (sr * decay / h * 2.0)) * std::sin (6.283185307 * h * f0 * i / sr + ph));
            }
    auto y = x;
    const int latency = c.run (y, semitones);
    y.erase (y.begin(), y.begin() + std::min ((size_t) latency, y.size()));
    y.resize (x.size(), 0.0f);
    const double ratio = std::exp2 (semitones / 12.0);
    std::vector<double> hnr, warble;
    for (int n = 0; n < 3; ++n)
    {
        std::vector<double> partials;
        for (double f0 : { roots[n], roots[n] * 1.4983, roots[n] * 2.0 })
            for (int h = 1; h <= 40 && h * f0 * ratio < 4000.0; ++h)
                partials.push_back (h * f0 * ratio);
        for (double t : { 0.4, 0.9, 1.4 })
            hnr.push_back (harmonicRatio (y, n * len + (int) (t * sr), partials, 0.006));
        // Level steps over 20 ms windows from 0.3 to 1.6 s, against the input's.
        double s = 0.0;
        int count = 0;
        for (int i = (int) (0.3 * sr); i < (int) (1.6 * sr); i += 960)
        {
            const float* a = y.data() + n * len + i;
            const float* b = x.data() + n * len + i;
            const double d = (db (rms (a + 960, 960)) - db (rms (a, 960))) - (db (rms (b + 960, 960)) - db (rms (b, 960)));
            s += d * d;
            ++count;
        }
        warble.push_back (std::sqrt (s / count));
    }
    return { median (hnr), median (warble) };
}

std::vector<float> lowPassed (std::vector<float> v)
{
    Biquad a, b;
    a.set (Biquad::Type::lowPass, sr, 650.0, 0.6);
    b.set (Biquad::Type::lowPass, sr, 900.0, 0.7);
    a.process (v.data(), (int) v.size());
    b.process (v.data(), (int) v.size());
    return v;
}

// Level (dB against the whole) in bands: < 100 Hz, 100-250, 250-1k, 1-4k, > 4k, from averaged FFT frames.
juce::String balance (const std::vector<float>& y)
{
    constexpr int order = 12, size = 1 << order;
    juce::dsp::FFT fft (order);
    const double edges[] { 0, 100, 250, 1000, 4000, 24000 };
    double band[5] {}, total = 0.0;
    std::vector<float> buf (2 * size);
    for (size_t i = 0; i + size <= y.size(); i += size)
    {
        std::fill (buf.begin(), buf.end(), 0.0f);
        for (int k = 0; k < size; ++k)
            buf[(size_t) k] = y[i + (size_t) k] * (float) (0.5 - 0.5 * std::cos (6.283185307 * k / (size - 1)));
        fft.performFrequencyOnlyForwardTransform (buf.data());
        for (int b = 1; b < size / 2; ++b)
        {
            const double f = b * sr / size, e = (double) buf[(size_t) b] * buf[(size_t) b];
            total += e;
            for (int k = 0; k < 5; ++k)
                if (f >= edges[k] && f < edges[k + 1])
                    band[k] += e;
        }
    }
    juce::String s;
    for (double b : band)
        s << juce::String (10.0 * std::log10 (b / total + 1.0e-12), 1) << " ";
    return s;
}

// The shifter as it ships (fast = Low latency mode); prints how its delay floats while the DI plays.
int spliceNow (std::vector<float>& v, float st, bool fast)
{
    PitchShifter p;
    p.prepare (sr, 256);
    p.setFast (fast);
    double sum = 0.0, lo = 1e9, hi = 0.0;
    int count = 0;
    processInBlocks (v, 256, [&] (float* d, int n)
    {
        const bool loud = rms (d, n) > 0.003f;
        p.process (d, n, st, 1.0f);
        if (loud)
        {
            sum += p.delayMs();
            lo = std::min (lo, p.delayMs());
            hi = std::max (hi, p.delayMs());
            ++count;
        }
    });
    std::printf ("    delay while playing: mean %.1f ms, %.1f-%.1f ms\n", sum / std::max (1, count), lo, hi);
    return p.latencySamples();
}

juce::String label (float st) { return (st > 0 ? "+" : "") + juce::String ((int) st); }
} // namespace

TEST ("pitch render: A/B files and measurements (AMPSTACK_PITCH_RENDER)")
{
    const auto outDir = juce::SystemStats::getEnvironmentVariable ("AMPSTACK_PITCH_RENDER", {});
    if (outDir.isEmpty())
        return;
    // A mono guitar DI recording to shift (any WAV file).
    const auto diPath = juce::SystemStats::getEnvironmentVariable ("AMPSTACK_PITCH_DI", {});
    if (diPath.isEmpty())
    {
        std::printf ("\nAMPSTACK_PITCH_RENDER needs AMPSTACK_PITCH_DI=<guitar DI .wav>, skipped.\n");
        return;
    }
    const auto di = loadMono (juce::File (diPath));
    CHECK (! di.empty());
    if (di.empty())
        return;
    const juce::File dir (outDir);
    dir.createDirectory();
    writeWav (dir.getChildFile ("00 DI dry.wav"), di);
    std::printf ("\nDI bands <100/250/1k/4k/rest: %s\n", balance (di).toRawUTF8());

    const int block = 256;
    std::vector<Candidate> candidates {
        { "A splice before", [] (std::vector<float>& v, float st)
          {
              // The version the user heard: single-period jumps, fixed 4 ms crossfades.
              PitchShifter p;
              p.prepare (sr, block);
              p.setMinJumpMs (5.0);
              p.setFadeShare (0.0);
              processInBlocks (v, block, [&] (float* d, int n) { p.process (d, n, st, 1.0f); });
              return 0;
          } },
        { "D splice new", [] (std::vector<float>& v, float st) { return spliceNow (v, st, false); } },
        // Low latency mode (#28): single-period jumps, 2 ms crossfades.
        { "E splice fast", [] (std::vector<float>& v, float st) { return spliceNow (v, st, true); } },
        { "B stretch 120ms", [] (std::vector<float>& v, float st)
          {
              StretchShifter p;
              p.prepare (sr, block, 120.0, 30.0);
              processInBlocks (v, block, [&] (float* d, int n) { p.process (d, n, st); });
              return p.latencySamples();
          } },
        { "C stretch 60ms", [] (std::vector<float>& v, float st)
          {
              StretchShifter p;
              p.prepare (sr, block, 60.0, 15.0);
              processInBlocks (v, block, [&] (float* d, int n) { p.process (d, n, st); });
              return p.latencySamples();
          } },
    };
    if (const auto only = juce::SystemStats::getEnvironmentVariable ("AMPSTACK_PITCH_ONLY", {}); only.isNotEmpty())
        candidates.erase (std::remove_if (candidates.begin(), candidates.end(),
                                          [&] (const Candidate& c) { return ! juce::String (c.name).startsWith (only); }),
                          candidates.end());

    std::printf ("\n%-18s %4s %7s %6s %6s %6s %7s %7s %7s %7s %6s %6s %5s\n", "candidate", "st", "lat ms", "tune%", "oct%",
                 "cents", "pWarb c", "lWarb dB", "atk ms", "HNR dB", "chHNR", "chWarb", "CPU%");
    for (auto& c : candidates)
        for (float st : { -12.0f, -5.0f, -2.0f, 12.0f })
        {
            auto wet = di;
            const auto t0 = std::chrono::steady_clock::now();
            const int latency = c.run (wet, st);
            const double seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
            const auto m = measure (di, wet, std::exp2 (st / 12.0));
            const auto [chordHnr, chordWarble] = chordQuality (c, st);
            std::printf ("%-18s %4d %7.1f %6.1f %6.1f %6.1f %7.2f %7.2f %7.1f %7.1f %6.1f %6.2f %5.2f   (reported %.1f ms)\n",
                         c.name.c_str(), (int) st, m.latency / 48.0, m.inTune, m.octaveOff, m.cents, m.pitchWarble, m.levelWarble,
                         m.attack, m.hnr, chordHnr, chordWarble, 100.0 * seconds / (di.size() / sr), latency / 48.0);
            if (st == -12.0f)
                std::printf ("    bands <100/250/1k/4k/rest: %s\n", balance (wet).toRawUTF8());

            // Files line up with the DI: the reported latency is cut off, the dry is not delayed.
            wet.erase (wet.begin(), wet.begin() + std::min ((size_t) latency, wet.size()));
            wet.resize (di.size(), 0.0f);
            std::vector<float> mix (di.size()), bass (di.size());
            const auto lp = lowPassed (wet);
            for (size_t i = 0; i < di.size(); ++i)
            {
                mix[i] = 0.5f * (di[i] + wet[i]);
                bass[i] = 0.5f * di[i] + lp[i];
            }
            const auto sub = dir.getChildFile (label (st) + " st");
            sub.createDirectory();
            const auto base = label (st) + " ";
            writeWav (sub.getChildFile (base + "wet - " + c.name + ".wav"), wet);
            writeWav (sub.getChildFile (base + "mix - " + c.name + ".wav"), mix);
            writeWav (sub.getChildFile (base + "bass - " + c.name + ".wav"), bass);
        }

    const auto refs = juce::StringArray::fromTokens (juce::SystemStats::getEnvironmentVariable ("AMPSTACK_PITCH_REFS", {}), ";", "");
    for (auto& ref : refs)
    {
        const auto y = loadMono (juce::File (ref));
        if (y.empty())
            continue;
        const auto m = measure (di, y, 0.5);
        std::printf ("%-18s %4d %7.1f %6.1f %6.1f %6.1f %7.2f %7.2f %7.1f %7.1f\n", juce::File (ref).getFileNameWithoutExtension().substring (0, 18).toRawUTF8(),
                     -12, m.latency / 48.0, m.inTune, m.octaveOff, m.cents, m.pitchWarble, m.levelWarble, m.attack, m.hnr);
        std::printf ("    bands <100/250/1k/4k/rest: %s\n", balance (y).toRawUTF8());
    }
}
