#include "Plugin.h"

namespace
{
    // 8 hatli geri beslemeli gecikme agi: kuyruk, secilen uzunlukta -60 dB'ye iner.
    void reverbTail (const juce::AudioBuffer<float>& in, juce::AudioBuffer<float>& out,
                     double sr, double seconds)
    {
        constexpr int N = 8;
        const double ms[N] = { 29.7, 37.1, 41.1, 43.7, 53.3, 61.9, 71.3, 79.7 };
        std::vector<float> line[N];
        int pos[N] {};
        float gain[N], lp[N] {};
        for (int i = 0; i < N; ++i)
        {
            const int len = juce::jmax (1, (int) (ms[i] * 0.001 * sr));
            line[i].assign ((size_t) len, 0.0f);
            gain[i] = (float) std::pow (10.0, -3.0 * len / (seconds * sr));
        }
        const float damp = (float) std::exp (-juce::MathConstants<double>::twoPi * 7000.0 / sr);

        for (int n = 0; n < out.getNumSamples(); ++n)
        {
            const float l = n < in.getNumSamples() ? in.getSample (0, n) : 0.0f;
            const float r = n < in.getNumSamples() ? in.getSample (1, n) : 0.0f;
            float v[N];
            for (int i = 0; i < N; ++i)
            {
                lp[i] = line[i][(size_t) pos[i]] * (1.0f - damp) + lp[i] * damp;
                v[i] = lp[i];
            }
            float outL = 0, outR = 0;
            for (int i = 0; i < N; ++i)
            {
                outL += (i & 1) ? -v[i] : v[i];
                outR += (i & 2) ? -v[i] : v[i];
            }
            out.setSample (0, n, outL * 0.35f);
            out.setSample (1, n, outR * 0.35f);

            for (int step = 1; step < N; step *= 2)          // Hadamard karistirma
                for (int i = 0; i < N; i += step * 2)
                    for (int j = i; j < i + step; ++j)
                    {
                        const float a = v[j], b = v[j + step];
                        v[j] = a + b;
                        v[j + step] = a - b;
                    }
            for (int i = 0; i < N; ++i)
            {
                line[i][(size_t) pos[i]] = v[i] * 0.353553f * gain[i] + ((i & 1) ? r : l) * 0.5f;
                pos[i] = (pos[i] + 1) % (int) line[i].size();
            }
        }
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout GelgitProcessor::layout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout p;

    p.add (std::make_unique<AudioParameterChoice> (ParameterID { "length", 1 }, "Length",
           StringArray { "1/4 BAR", "1/2 BAR", "1 BAR", "2 BAR", "4 BAR" }, 2));
    p.add (std::make_unique<AudioParameterChoice> (ParameterID { "rate", 1 }, "Rate",
           StringArray { "OFF", "1/2", "1/4", "1/8", "1/16", "1/32" }, 0));
    p.add (std::make_unique<AudioParameterFloat> (ParameterID { "mix", 1 }, "Dry/Wet",
           NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f,
           AudioParameterFloatAttributes().withStringFromValueFunction (
               [] (float v, int) { return String (roundToInt (v)) + " %"; })));
    p.add (std::make_unique<AudioParameterFloat> (ParameterID { "width", 1 }, "Width",
           NormalisableRange<float> (0.0f, 200.0f, 1.0f), 100.0f,
           AudioParameterFloatAttributes().withStringFromValueFunction (
               [] (float v, int) { return String (roundToInt (v)) + " %"; })));
    p.add (std::make_unique<AudioParameterFloat> (ParameterID { "lowcut", 1 }, "Low Cut",
           NormalisableRange<float> (20.0f, 1000.0f, 1.0f, 0.4f), 20.0f,
           AudioParameterFloatAttributes().withStringFromValueFunction (
               [] (float v, int) { return String (roundToInt (v)) + " Hz"; })));
    return p;
}

GelgitProcessor::GelgitProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      params (*this, nullptr, "Gelgit", layout())
{
    startTimerHz (10);
}

bool GelgitProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    return out == l.getMainInputChannelSet()
        && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}

void GelgitProcessor::prepareToPlay (double sampleRate, int)
{
    const juce::ScopedLock sl (dataLock);
    const int size = (int) (sampleRate * maxSeconds);
    if (hostRate != sampleRate || recording.getNumSamples() != size)
    {
        hostRate = sampleRate;
        recording.setSize (2, size);
        recording.clear();
        recorded = 0;
        state = Capture::idle;
    }
    playing = false;
}

void GelgitProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int num = buffer.getNumSamples();
    const int chans = buffer.getNumChannels();
    if (chans == 0 || num == 0) return;

    if (auto* head = getPlayHead())
        if (auto position = head->getPosition())
            if (auto t = position->getBpm())
                if (*t > 0) bpm = *t;

    auto s = state.load();

    // CAPTURE: ses gelene kadar bekler, boylece basta bosluk olmaz
    if (s == Capture::armed && buffer.getMagnitude (0, num) > 0.003f)
    {
        recorded = 0;
        state = s = Capture::recording;
    }
    if (s == Capture::recording)
    {
        const int start = recorded.load();
        const int n = juce::jmin (num, recording.getNumSamples() - start);
        for (int c = 0; c < 2; ++c)
            recording.copyFrom (c, start, buffer, juce::jmin (c, chans - 1), 0, n);
        recorded = start + n;
        if (start + n >= recording.getNumSamples() || stopRequested.load())
            state = Capture::finished;
    }
    stopRequested = false;

    // PLAY: sonucu cikisa verir. Diger zamanlarda giris aynen gecer.
    if (playing.load())
    {
        const juce::SpinLock::ScopedTryLockType tl (resultLock);
        if (! tl.isLocked()) return;
        const double step = sourceRate / hostRate;
        double pos = playPos.load();
        const int total = result.getNumSamples();
        for (int i = 0; i < num; ++i)
        {
            const int a = (int) pos;
            if (a >= total - 1) { playing = false; break; }
            const float f = (float) (pos - a);
            for (int c = 0; c < chans; ++c)
            {
                const int rc = juce::jmin (c, 1);
                buffer.setSample (c, i, result.getSample (rc, a) * (1.0f - f)
                                      + result.getSample (rc, a + 1) * f);
            }
            pos += step;
        }
        playPos = pos;
    }
}

void GelgitProcessor::startCapture()
{
    if (recording.getNumSamples() == 0) return;
    playing = false;
    stopRequested = false;
    recorded = 0;
    state = Capture::armed;
}

void GelgitProcessor::startPreview()
{
    if (! hasResult()) return;
    playPos = 0.0;
    playing = true;
}

void GelgitProcessor::stopAll()
{
    playing = false;
    auto expected = Capture::armed;
    if (! state.compare_exchange_strong (expected, Capture::idle) && expected == Capture::recording)
    {
        stopRequested = true;
        state = Capture::finished;
    }
}

double GelgitProcessor::previewPosition() const
{
    return hasResult() ? juce::jlimit (0.0, 1.0, playPos.load() / result.getNumSamples()) : 0.0;
}

juce::String GelgitProcessor::settingsKey() const
{
    juce::String k;
    for (auto* id : { "length", "rate", "mix", "width", "lowcut" })
        k << params.getRawParameterValue (id)->load() << ',';
    return k << bpm.load();
}

void GelgitProcessor::update()
{
    const juce::ScopedLock sl (dataLock);
    bool fresh = false;

    if (state.load() == Capture::finished)
    {
        const int n = recorded.load();
        if (n > 64)
        {
            source.setSize (2, n);
            for (int c = 0; c < 2; ++c) source.copyFrom (c, 0, recording, c, 0, n);
            sourceRate = hostRate;
            fresh = true;
        }
        state = Capture::idle;
    }

    if (source.getNumSamples() > 0 && (fresh || settingsKey() != lastKey))
        render();
}

void GelgitProcessor::render()
{
    lastKey = settingsKey();
    const double sr = sourceRate;
    const double beat = 60.0 / bpm.load();
    const double bars[] = { 0.25, 0.5, 1.0, 2.0, 4.0 };
    const double seconds = bars[(int) params.getRawParameterValue ("length")->load()] * 4.0 * beat;
    const int swell = (int) (seconds * sr);
    const int dryLen = source.getNumSamples();

    // Sesi ters cevir -> reverb -> tekrar ters cevir
    juce::AudioBuffer<float> reversed (source);
    reversed.reverse (0, dryLen);
    juce::AudioBuffer<float> wet (2, dryLen + swell);
    reverbTail (reversed, wet, sr, seconds);
    wet.reverse (0, wet.getNumSamples());        // ilk "swell" ornek = sese dogru kabaran kisim

    // Low cut (24 dB/oktav)
    const float cut = params.getRawParameterValue ("lowcut")->load();
    for (int c = 0; c < 2; ++c)
        for (int stage = 0; stage < 2; ++stage)
        {
            juce::IIRFilter hp;
            hp.setCoefficients (juce::IIRCoefficients::makeHighPass (sr, cut));
            hp.processSamples (wet.getWritePointer (c), swell);
        }

    // Width (mid/side)
    const float width = params.getRawParameterValue ("width")->load() / 100.0f;
    for (int i = 0; i < swell; ++i)
    {
        const float l = wet.getSample (0, i), r = wet.getSample (1, i);
        const float mid = 0.5f * (l + r), side = 0.5f * (l - r) * width;
        wet.setSample (0, i, mid + side);
        wet.setSample (1, i, mid - side);
    }

    // Seviyeyi orijinal sesin tepesine esitle
    const float peak = wet.getMagnitude (0, swell);
    const float target = source.getMagnitude (0, dryLen);
    if (peak > 1.0e-6f) wet.applyGain (0, swell, target / peak);

    // Rate: tempoya kilitli nabiz, sesin girdigi ana hizali
    const int rate = (int) params.getRawParameterValue ("rate")->load();
    if (rate > 0)
    {
        const double beats[] = { 0.0, 2.0, 1.0, 0.5, 0.25, 0.125 };
        const double period = beats[rate] * beat * sr;
        for (int i = 0; i < swell; ++i)
        {
            const double phase = std::fmod ((double) (swell - i), period) / period;
            const float g = (float) (0.55 + 0.45 * std::cos (juce::MathConstants<double>::twoPi * phase));
            for (int c = 0; c < 2; ++c) wet.setSample (c, i, wet.getSample (c, i) * g);
        }
    }

    // Sonuc: [ters reverb][orijinal ses]. Dry/Wet ikisinin dengesi.
    const float mix = params.getRawParameterValue ("mix")->load() / 100.0f;
    const float wetGain = juce::jmin (1.0f, 2.0f * mix);
    const float dryGain = juce::jmin (1.0f, 2.0f * (1.0f - mix));
    const bool keepDry = dryGain > 0.0f;
    juce::AudioBuffer<float> out (2, swell + (keepDry ? dryLen : 0));
    out.clear();
    const int fadeOut = juce::jmin (swell, (int) (0.005 * sr));
    for (int c = 0; c < 2; ++c)
    {
        out.copyFrom (c, 0, wet, c, 0, swell);
        out.applyGain (c, 0, swell, wetGain);
        out.applyGainRamp (c, swell - fadeOut, fadeOut, 1.0f, 0.0f);
        if (keepDry) out.addFrom (c, swell, source, c, 0, dryLen, dryGain);
    }
    const float top = out.getMagnitude (0, out.getNumSamples());
    if (top > 0.99f) out.applyGain (0.99f / top);

    {
        const juce::SpinLock::ScopedLockType tl (resultLock);
        std::swap (result, out);
        playing = false;
    }
    ++version;
}

bool GelgitProcessor::writeWav (const juce::File& file) const
{
    if (! hasResult()) return false;
    file.getParentDirectory().createDirectory();
    file.deleteFile();
    std::unique_ptr<juce::FileOutputStream> stream (file.createOutputStream());
    if (stream == nullptr) return false;
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> writer (wav.createWriterFor (stream.get(), sourceRate, 2, 24, {}, 0));
    if (writer == nullptr) return false;
    stream.release();
    return writer->writeFromAudioSampleBuffer (result, 0, result.getNumSamples());
}

// Proje kaydedilince ayarlar ve yakalanan ses de saklanir
void GelgitProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    const juce::ScopedLock sl (dataLock);
    juce::MemoryOutputStream s (dest, false);
    s.writeString (params.copyState().toXmlString());
    s.writeDouble (sourceRate);
    s.writeInt (source.getNumSamples());
    for (int c = 0; c < source.getNumChannels() && source.getNumSamples() > 0; ++c)
        s.write (source.getReadPointer (c), sizeof (float) * (size_t) source.getNumSamples());
}

void GelgitProcessor::setStateInformation (const void* data, int size)
{
    const juce::ScopedLock sl (dataLock);
    juce::MemoryInputStream s (data, (size_t) size, false);
    if (auto xml = juce::parseXML (s.readString()))
        params.replaceState (juce::ValueTree::fromXml (*xml));
    const double rate = s.readDouble();
    const int n = s.readInt();
    if (rate > 0 && n > 0 && (juce::int64) n * 2 * (juce::int64) sizeof (float) <= s.getNumBytesRemaining())
    {
        source.setSize (2, n);
        for (int c = 0; c < 2; ++c)
            s.read (source.getWritePointer (c), (int) sizeof (float) * n);
        sourceRate = rate;
        lastKey.clear();
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GelgitProcessor(); }
