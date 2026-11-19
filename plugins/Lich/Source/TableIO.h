#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <dsp/LichResynth.h>

/** Wavetable files: import (frame length from the 'clm ' chunk or guessed), PHYLACTERY resynthesis of any sample,
    export as 32-bit float WAV with a 'clm ' chunk (2048 samples per frame), and compact encoding for the plugin state. */
namespace tableio
{
using sdsp::lich::Wavetable;

struct Result
{
    std::shared_ptr<Wavetable> table;
    juce::String message;
    bool resynthesised = false;
};

inline juce::AudioFormatManager& formats()
{
    static juce::AudioFormatManager m;
    static const bool registered = [] { m.registerBasicFormats(); return true; }();
    juce::ignoreUnused (registered);
    return m;
}

inline juce::String wildcard() { return formats().getWildcardForAllFormats(); }

inline bool isAudioFile (const juce::File& f)
{
    return formats().findFormatForFileExtension (f.getFileExtension()) != nullptr;
}

/** 'clm ' chunk ("<!>2048 ...") of a WAV file; 0 if there is none. */
inline int clmFrameSize (const juce::File& file)
{
    juce::FileInputStream in (file);
    if (! in.openedOk()) return 0;
    char id[4];
    if (in.read (id, 4) != 4 || std::memcmp (id, "RIFF", 4) != 0) return 0;
    in.readInt();
    if (in.read (id, 4) != 4 || std::memcmp (id, "WAVE", 4) != 0) return 0;
    while (! in.isExhausted())
    {
        if (in.read (id, 4) != 4) break;
        const auto size = (juce::int64) (juce::uint32) in.readInt();
        if (std::memcmp (id, "clm ", 4) == 0)
        {
            juce::MemoryBlock mb;
            in.readIntoMemoryBlock (mb, (size_t) std::min<juce::int64> (size, 256));
            const auto txt = mb.toString();
            const int at = txt.indexOf ("<!>");
            if (at >= 0)
            {
                const int v = txt.substring (at + 3).getIntValue();
                if (v >= 16 && v <= 65536) return v;
            }
            return 0;
        }
        in.setPosition (in.getPosition() + size + (size & 1));
    }
    return 0;
}

/** Reads a file as mono (channels averaged), at most maxSeconds. */
inline bool readMono (const juce::File& file, std::vector<float>& out, double& sampleRate, juce::String& error, double maxSeconds = 60.0)
{
    std::unique_ptr<juce::AudioFormatReader> r (formats().createReaderFor (file));
    if (r == nullptr) { error = "CANNOT READ " + file.getFileName(); return false; }
    sampleRate = r->sampleRate > 0 ? r->sampleRate : 44100.0;
    const auto n = (int) std::min<juce::int64> (r->lengthInSamples, (juce::int64) (maxSeconds * sampleRate));
    if (n <= 0) { error = "EMPTY FILE"; return false; }
    const int ch = (int) std::max (1u, r->numChannels);
    juce::AudioBuffer<float> buf (ch, n);
    r->read (&buf, 0, n, 0, true, true);
    out.assign ((size_t) n, 0.0f);
    for (int c = 0; c < ch; ++c)
    {
        const float* s = buf.getReadPointer (c);
        for (int i = 0; i < n; ++i) out[(size_t) i] += s[i] / (float) ch;
    }
    return true;
}

inline juce::String tableName (const juce::File& f) { return f.getFileNameWithoutExtension().toUpperCase().substring (0, 22); }

/** PHYLACTERY: any sample -> wavetable. */
inline Result resynthesise (const juce::File& file, const std::atomic<bool>* cancel = nullptr)
{
    Result res;
    std::vector<float> x;
    double sr = 44100.0;
    if (! readMono (file, x, sr, res.message, 30.0)) return res;
    auto r = sdsp::lich::Resynth::analyse (x.data(), (int) x.size(), sr, 0, cancel);
    if (cancel != nullptr && cancel->load()) return res;
    if (r.table == nullptr || r.table->peak() < 1.0e-6f) { res.message = "NOTHING TO DRINK IN " + file.getFileName(); return res; }
    r.table->name = tableName (file).toStdString();
    res.table = r.table;
    res.resynthesised = true;
    res.message = (r.pitched ? "RESYNTHESISED, ROOT " + juce::String (juce::roundToInt (r.rootHz)) + " HZ" : juce::String ("RESYNTHESISED (NO PITCH, MAPPED TO C3)"))
                  + ", " + juce::String (r.table->frames) + " FRAMES";
    return res;
}

/** Wavetable file -> table. A file that is no wavetable is resynthesised if allowed. */
inline Result importFile (const juce::File& file, bool resynthFallback, const std::atomic<bool>* cancel = nullptr)
{
    Result res;
    std::vector<float> x;
    double sr = 44100.0;
    if (! readMono (file, x, sr, res.message, 120.0)) return res;
    int frame = clmFrameSize (file);
    const bool fromChunk = frame > 0;
    if (frame <= 0) frame = sdsp::lich::Resynth::guessFrameLength (x.data(), (int) x.size());
    if (frame <= 0 || (int) x.size() < frame)
    {
        if (resynthFallback) return resynthesise (file, cancel);
        res.message = "NO FRAME LENGTH FOUND - TRY RESYNTH";
        return res;
    }
    res.table = sdsp::lich::Resynth::fromFrames (x.data(), (int) x.size(), frame);
    res.table->name = tableName (file).toStdString();
    const int srcFrames = (int) x.size() / frame;
    res.message = "IMPORTED " + juce::String (srcFrames) + " X " + juce::String (frame) + juce::String (fromChunk ? " (CLM)" : " (DETECTED)")
                  + juce::String (srcFrames > sdsp::lich::maxFrames ? " -> 256" : "");
    return res;
}

/** 32-bit float WAV, 2048 samples per frame, with a 'clm ' chunk. */
inline bool exportWav (const Wavetable& t, const juce::File& file)
{
    juce::MemoryOutputStream data;
    for (float v : t.wave) data.writeFloat (v);
    const juce::String clm = "<!>2048 10000000 wavetable (n-f.pro Lich)";
    juce::MemoryBlock clmBlock (clm.toRawUTF8(), (size_t) clm.getNumBytesAsUTF8());
    if (clmBlock.getSize() & 1) clmBlock.append ("\0", 1);

    file.deleteFile();
    juce::FileOutputStream out (file);
    if (! out.openedOk()) return false;
    const auto fmtSize = 16u, dataSize = (juce::uint32) data.getDataSize();
    const auto riffSize = 4u + (8u + fmtSize) + (8u + (juce::uint32) clmBlock.getSize()) + (8u + dataSize);
    out.write ("RIFF", 4); out.writeInt ((int) riffSize); out.write ("WAVE", 4);
    out.write ("fmt ", 4); out.writeInt ((int) fmtSize);
    out.writeShort (3); out.writeShort (1);                 // IEEE float, mono
    out.writeInt (44100); out.writeInt (44100 * 4);
    out.writeShort (4); out.writeShort (32);
    out.write ("clm ", 4); out.writeInt ((int) clmBlock.getSize()); out.write (clmBlock.getData(), clmBlock.getSize());
    out.write ("data", 4); out.writeInt ((int) dataSize); out.write (data.getData(), data.getDataSize());
    out.flush();
    return ! out.getStatus().failed();
}

/** Table -> text for the plugin state (16-bit samples, gzip, base64). */
inline juce::String encode (const Wavetable& t)
{
    const float pk = std::max (t.peak(), 1.0e-9f);
    juce::MemoryOutputStream raw;
    raw.writeFloat (pk);
    for (float v : t.wave) raw.writeShort ((short) juce::jlimit (-32767, 32767, juce::roundToInt (v / pk * 32767.0f)));
    juce::MemoryOutputStream zipped;
    {
        juce::GZIPCompressorOutputStream gz (zipped, 6);
        gz.write (raw.getData(), raw.getDataSize());
    }
    return zipped.getMemoryBlock().toBase64Encoding();
}

inline std::shared_ptr<Wavetable> decode (const juce::String& text, int frames)
{
    juce::MemoryBlock zipped;
    if (! zipped.fromBase64Encoding (text)) return nullptr;
    juce::MemoryInputStream zin (zipped, false);
    juce::GZIPDecompressorInputStream gz (zin);
    juce::MemoryBlock raw;
    gz.readIntoMemoryBlock (raw);
    frames = juce::jlimit (1, sdsp::lich::maxFrames, frames);
    if ((int) raw.getSize() < 4 + frames * sdsp::lich::frameLen * 2) return nullptr;
    juce::MemoryInputStream in (raw, false);
    const float pk = in.readFloat();
    auto t = std::make_shared<Wavetable>();
    t->resize (frames);
    for (auto& v : t->wave) v = (float) in.readShort() / 32767.0f * pk;
    static const sdsp::lich::Fft fft (sdsp::lich::frameLen);
    t->analyseAll (fft);
    return t;
}
} // namespace tableio
