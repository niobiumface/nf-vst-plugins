// Plays notes through the real LichProcessor while the editor animates and renders the editor into PNGs
// (visual check without a host).
// Usage: lich_snapshot <outDir>             -> lich_<page>.png at 3x (with scanlines, like in a DAW)
//        lich_snapshot <outDir> --web       -> preview.png (native 400x250)
//        lich_snapshot <outDir> --anim      -> anim_f_NNN.png (native, 30 fps): scan the pages, warp, soul drain, freeze
//        lich_snapshot <outDir> --scenes    -> scene_<bass|lead|pad|pluck|vox|drone|fx>/f_NNN.png (native, 30 fps, 2 s)
//        lich_snapshot <outDir> --splash    -> splash_NNN.png (native, 20 fps) + splash.wav
//        lich_snapshot <outDir> --wav       -> preset_NNN.wav for every preset, prints peak / RMS
//        lich_snapshot <outDir> --cpu       -> CPU: worst case and typical
//        lich_snapshot <outDir> --resynth [file] -> resynthesises a file (default: a synthetic sung vowel sweep),
//                                             exports it as resynth.wav + a wavetable round trip, renders the editor
#include "../plugins/Lich/Source/PluginProcessor.h"
#include "../plugins/Lich/Source/PluginEditor.h"
#include <juce_audio_formats/juce_audio_formats.h>

namespace
{
constexpr double sr = 48000.0;
constexpr int block = 800; // 1/60 s

void writePng (const juce::Image& img, const juce::File& f)
{
    f.deleteFile();
    juce::FileOutputStream os (f);
    juce::PNGImageFormat().writeImageToStream (img, os);
    std::printf ("%s\n", f.getFullPathName().toRawUTF8());
}

void writeWav (const juce::AudioBuffer<float>& buf, int n, const juce::File& f, int ch = 2)
{
    f.deleteFile();
    juce::WavAudioFormat fmt;
    std::unique_ptr<juce::OutputStream> os (new juce::FileOutputStream (f));
    auto w = fmt.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (ch).withBitsPerSample (24));
    w->writeFromAudioSampleBuffer (buf, 0, n);
}

juce::Image nativeFrame (LichEditor& ed)
{
    ed.showScanlines = false;
    const auto big = ed.createComponentSnapshot (ed.getLocalBounds(), true, 1.0f);
    const int s = ed.getPixelScale();
    juce::Image out (juce::Image::RGB, LichEditor::W, LichEditor::H, false);
    for (int y = 0; y < LichEditor::H; ++y)
        for (int x = 0; x < LichEditor::W; ++x)
            out.setPixelAt (x, y, big.getPixelAt (x * s + s / 2, y * s + s / 2));
    return out;
}

struct Player
{
    LichProcessor& proc;
    juce::AudioBuffer<float> buf { 2, block };
    juce::MidiBuffer pending;

    void on (int note, float vel = 0.8f) { pending.addEvent (juce::MidiMessage::noteOn (1, note, vel), 0); }
    void off (int note) { pending.addEvent (juce::MidiMessage::noteOff (1, note), 0); }

    void run (LichEditor* ed, double seconds, juce::AudioBuffer<float>* capture = nullptr, int* written = nullptr)
    {
        for (int b = 0; b < (int) std::lround (seconds * 60.0); ++b)
        {
            juce::MidiBuffer midi;
            midi.swapWith (pending);
            proc.processBlock (buf, midi);
            if (capture != nullptr && *written + block <= capture->getNumSamples())
            {
                for (int c = 0; c < 2; ++c) capture->copyFrom (c, *written, buf, c, 0, block);
                *written += block;
            }
            if (ed != nullptr) ed->advanceForTest (1.0f / 60.0f);
        }
    }
};

/** A sung "aa-ee-ii-oo" with vibrato around 196 Hz (test input for the resynthesis). */
juce::File makeVowelSample (const juce::File& dir)
{
    const int n = (int) (sr * 2.5);
    juce::AudioBuffer<float> b (1, n);
    double ph = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double t = i / sr;
        const double f0 = 196.0 * (1.0 + 0.01 * std::sin (2.0 * juce::MathConstants<double>::pi * 5.5 * t));
        ph += f0 / sr;
        const float v = (float) (t / 2.5 * 3.99);
        double s = 0.0;
        for (int h = 1; h * f0 < 8000.0; ++h)
            s += std::sin (2.0 * juce::MathConstants<double>::pi * h * ph) / h * sdsp::lich::factory::detail::vowelGain (v, (float) (h * f0));
        b.setSample (0, i, (float) (0.25 * s * std::min (1.0, t * 8.0) * std::min (1.0, (2.5 - t) * 8.0)));
    }
    const auto f = dir.getChildFile ("vowels_input.wav");
    writeWav (b, n, f, 1);
    return f;
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File outDir (argc > 1 ? juce::String (argv[1]) : juce::File::getCurrentWorkingDirectory().getFullPathName());
    outDir.createDirectory();
    const juce::String opt = argc > 2 ? juce::String (argv[2]) : juce::String();

    LichProcessor proc;
    proc.setPlayConfigDetails (0, 2, sr, block);
    proc.prepareToPlay (sr, block);
    Player pl { proc };
    auto set = [&] (const juce::String& id, float v)
    {
        auto* p = proc.apvts.getParameter (id);
        p->setValueNotifyingHost (p->convertTo0to1 (v));
    };

    if (opt == "--splash")
    {
        proc.apvts.state.setProperty ("uiScale", 2, nullptr);
        std::unique_ptr<LichEditor> ed (static_cast<LichEditor*> (proc.createEditor()));
        juce::AudioBuffer<float> wav (2, (int) (sr * 4.0));
        wav.clear();
        int frame = 0, written = 0;
        for (int b = 0; b < 4 * 60; ++b)
        {
            pl.run (nullptr, 1.0 / 60.0, &wav, &written);
            ed->advanceForTest (1.0f / 60.0f);
            if (b % 3 == 0) writePng (nativeFrame (*ed), outDir.getChildFile (juce::String::formatted ("splash_%03d.png", frame++)));
        }
        writeWav (wav, written, outDir.getChildFile ("splash.wav"));
        return 0;
    }

    proc.splashPending = false;

    if (opt == "--wav")
    {
        for (int i = 0; i < presets::count(); ++i)
        {
            proc.setCurrentProgram (i);
            proc.prepareToPlay (sr, block);
            const auto& pr = presets::bank()[(size_t) i];
            juce::AudioBuffer<float> wav (2, (int) (sr * 7.0));
            wav.clear();
            int written = 0;
            if (pr.bank == 0 || pr.bank == 1 || pr.bank == 3)
            {
                const int base = pr.bank == 0 ? 36 : 60;
                const int seq[] = { 0, 7, 12, 10, 0 };
                for (int n : seq) { pl.on (base + n); pl.run (nullptr, 0.4, &wav, &written); pl.off (base + n); pl.run (nullptr, 0.08, &wav, &written); }
                pl.run (nullptr, 1.5, &wav, &written);
            }
            else
            {
                for (int n : { 48, 55, 60, 63 }) pl.on (n, 0.85f);
                pl.run (nullptr, pr.bank == 7 ? 2.5 : 3.5, &wav, &written);
                for (int n : { 48, 55, 60, 63 }) pl.off (n);
                pl.run (nullptr, 3.0, &wav, &written);
            }
            float peak = 0.0f;
            double sum = 0.0;
            for (int c = 0; c < 2; ++c)
                for (int s = 0; s < written; ++s) { const float v = wav.getSample (c, s); peak = std::max (peak, std::abs (v)); sum += v * v; }
            const double rms = std::sqrt (sum / (2.0 * written));
            writeWav (wav, written, outDir.getChildFile (juce::String::formatted ("preset_%03d.wav", i)));
            std::printf ("%3d %-28s peak %6.1f dB  rms %6.1f dB\n", i, proc.getProgramName (i).toRawUTF8(),
                         juce::Decibels::gainToDecibels (peak, -100.0f), juce::Decibels::gainToDecibels ((float) rms, -100.0f));
        }
        return 0;
    }

    if (opt == "--cpu")
    {
        auto measure = [&] (const char* name, std::initializer_list<int> notes)
        {
            for (int n : notes) pl.on (n);
            pl.run (nullptr, 0.3);
            const double seconds = 8.0;
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            pl.run (nullptr, seconds);
            const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
            std::printf ("%-46s %.1f %% of one core\n", name, ms / (seconds * 10.0));
            for (int n : notes) pl.off (n);
            pl.run (nullptr, 2.0);
        };
        proc.setCurrentProgram (0);
        set (params::ampR, 0.01f);
        measure ("INIT, 4 voices", { 48, 55, 60, 64 });
        proc.setCurrentProgram (11); // SOUL DRAIN pad
        set (params::ampR, 0.01f);
        set (params::ampA, 0.01f);
        measure ("SOUL DRAIN pad, 4 voices", { 48, 55, 60, 63 });
        for (int o = 0; o < 2; ++o)
        {
            set (params::oscId (o, "uni"), 8.0f);
            set (params::oscId (o, "level"), 60.0f);
            set (params::oscId (o, "w1type"), 2.0f);
            set (params::oscId (o, "w1amt"), 30.0f);
            set (params::oscId (o, "w2type"), 5.0f);
            set (params::oscId (o, "w2amt"), 30.0f);
            set (params::oscId (o, "shift"), 5.0f);
            set (params::oscId (o, "blur"), 30.0f);
        }
        set (params::slotId (0, "src"), 2.0f); set (params::slotId (0, "dst"), 3.0f); set (params::slotId (0, "amt"), 80.0f);
        set (params::lfo2Rate, 7.0f);
        set (params::filterId (1, "on"), 1.0f);
        set (params::subLevel, 30.0f);
        set (params::noiseLevel, 10.0f);
        measure ("worst: 8 voices, 2x8 unison, warps, LFO scan", { 36, 43, 48, 52, 55, 60, 64, 67 });
        return 0;
    }

    const bool web = opt == "--web";
    proc.apvts.state.setProperty ("uiScale", web ? 2 : 3, nullptr);
    std::unique_ptr<LichEditor> ed (static_cast<LichEditor*> (proc.createEditor()));

    auto shot = [&] (const juce::String& name)
    {
        if (web) return;
        ed->showScanlines = true;
        writePng (ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f), outDir.getChildFile ("lich_" + name + ".png"));
    };

    if (opt == "--resynth")
    {
        const juce::File input = argc > 3 ? juce::File (juce::String (argv[3])) : makeVowelSample (outDir);
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        auto r = tableio::resynthesise (input);
        std::printf ("resynth: %s (%.0f ms)\n", r.message.toRawUTF8(), juce::Time::getMillisecondCounterHiRes() - t0);
        if (r.table == nullptr) return 1;
        proc.publishTable (0, r.table);
        const auto exported = outDir.getChildFile ("resynth.wav");
        proc.exportTable (0, exported);
        std::printf ("clm frame size of export: %d\n", tableio::clmFrameSize (exported));
        auto back = tableio::importFile (exported, false);
        std::printf ("re-import: %s\n", back.message.toRawUTF8());
        // the state round trip of a user table
        juce::MemoryBlock mb;
        proc.getStateInformation (mb);
        LichProcessor other;
        other.setStateInformation (mb.getData(), (int) mb.getSize());
        auto a = proc.getTable (0), b = other.getTable (0);
        float err = 0.0f;
        for (size_t i = 0; i < a->wave.size(); ++i) err = std::max (err, std::abs (a->wave[i] - b->wave[i]));
        std::printf ("state: %d bytes, table round trip max error %.5f, frames %d/%d\n", (int) mb.getSize(), err, a->frames, b->frames);
        set (params::oscId (0, "interp"), 1.0f);
        set (params::slotId (0, "src"), 1.0f); set (params::slotId (0, "dst"), 1.0f); set (params::slotId (0, "amt"), 100.0f);
        set (params::lfo1Rate, 0.4f);
        set (params::oscId (1, "level"), 0.0f);
        juce::AudioBuffer<float> wav (2, (int) (sr * 6.0));
        wav.clear();
        int written = 0;
        for (int n : { 43, 55, 62 }) pl.on (n);
        pl.run (ed.get(), 4.0, &wav, &written);
        for (int n : { 43, 55, 62 }) pl.off (n);
        pl.run (ed.get(), 1.5, &wav, &written);
        writeWav (wav, written, outDir.getChildFile ("resynth_played.wav"));
        ed->setPageForTest (LichEditor::pageEdit, 0);
        pl.run (ed.get(), 0.3);
        shot ("resynth_edit");
        return 0;
    }

    // --scenes: one bank archetype each (native, 30 fps, 2 s after a 1 s warm-up) -> scene_<name>/f_NNN.png
    if (opt == "--scenes")
    {
        struct Scene { const char* name; int preset; std::vector<int> notes; double every; };
        const Scene scenes[] = { { "bass", 2, { 36 }, 0.5 }, { "lead", 7, { 60, 67 }, 1.0 }, { "pad", 11, { 48, 55, 60, 63 }, 0.0 },
                                 { "pluck", 17, { 60, 64, 67 }, 0.5 }, { "vox", 26, { 55, 62 }, 0.0 }, { "drone", 31, { 36, 43 }, 0.0 },
                                 { "fx", 39, { 48 }, 0.0 } };
        for (auto& s : scenes)
        {
            for (int n = 0; n < 128; ++n) pl.off (n);
            pl.run (ed.get(), 0.6);
            proc.setCurrentProgram (s.preset);
            for (int n : s.notes) pl.on (n);
            const auto dir = outDir.getChildFile (juce::String ("scene_") + s.name);
            dir.createDirectory();
            int frame = 0;
            for (int b = 0; b < 180; ++b) // 3 s at 60 Hz, frames from 1 s on
            {
                if (s.every > 0.0 && b > 0 && b % (int) (s.every * 60.0) == 0) { for (int n : s.notes) pl.off (n); for (int n : s.notes) pl.on (n); }
                pl.run (ed.get(), 1.0 / 60.0);
                if (b >= 60 && b % 2 == 0) writePng (nativeFrame (*ed), dir.getChildFile (juce::String::formatted ("f_%03d.png", frame++)));
            }
        }
        for (int n = 0; n < 128; ++n) pl.off (n);
        return 0;
    }

    if (opt == "--anim")
    {
        proc.setCurrentProgram (0);
        set (params::oscId (0, "uni"), 3.0f);
        set (params::oscId (1, "level"), 40.0f);
        int frame = 0;
        auto frames = [&] (double sec, const std::function<void (double)>& fn)
        {
            const int n = (int) (sec * 60.0);
            for (int b = 0; b < n; ++b)
            {
                if (fn) fn ((double) b / n);
                pl.run (ed.get(), 1.0 / 60.0);
                if (b % 2 == 0) writePng (nativeFrame (*ed), outDir.getChildFile (juce::String::formatted ("anim_f_%03d.png", frame++)));
            }
        };
        pl.on (48); pl.on (55); pl.on (60);
        frames (2.0, [&] (double t) { set (params::oscId (0, "pos"), (float) (t * 100.0)); });
        set (params::oscId (0, "w1type"), 2.0f);
        frames (1.5, [&] (double t) { set (params::oscId (0, "w1amt"), (float) (std::sin (t * 3.14159) * 60.0)); });
        set (params::drainAmount, 60.0f);
        set (params::drainScatter, 40.0f);
        frames (1.5, nullptr);
        set (params::drainFreeze, 1.0f);
        frames (1.5, nullptr);
        return 0;
    }

    // a lively patch: scanning, a warp, drain
    proc.setCurrentProgram (0);
    set (params::oscId (0, "pos"), 55.0f);
    set (params::oscId (0, "uni"), 4.0f);
    set (params::oscId (0, "w1type"), 3.0f);
    set (params::oscId (0, "w1amt"), 35.0f);
    set (params::oscId (1, "level"), 50.0f);
    set (params::oscId (1, "pos"), 30.0f);
    set (params::oscId (0, "shift"), 4.0f);
    set (params::oscId (0, "tilt"), -2.0f);
    set (params::slotId (0, "src"), 1.0f); set (params::slotId (0, "dst"), 1.0f); set (params::slotId (0, "amt"), 25.0f);
    set (params::lfo1Rate, 1.5f);
    set (params::ampS, 90.0f);
    for (int n : { 48, 55, 60, 64 }) pl.on (n);
    pl.run (ed.get(), 1.2);

    if (web)
    {
        set (params::drainAmount, 50.0f);
        pl.run (ed.get(), 1.0);
        writePng (nativeFrame (*ed), outDir.getChildFile ("preview.png"));
        return 0;
    }
    const char* names[] = { "osc", "spect", "mix", "filter", "mod", "matrix", "edit" };
    for (int pg = 0; pg < LichEditor::numPages; ++pg)
    {
        if (pg == LichEditor::pageSpect) { set (params::drainAmount, 60.0f); set (params::drainScatter, 35.0f); }
        ed->setPageForTest (pg, 0);
        pl.run (ed.get(), pg == LichEditor::pageSpect ? 1.5 : 0.3);
        shot (names[pg]);
    }
    set (params::drainFreeze, 1.0f);
    ed->setPageForTest (LichEditor::pageOsc, 0);
    pl.run (ed.get(), 1.0);
    shot ("frozen");
    for (int n : { 48, 55, 60, 64 }) pl.off (n);
    pl.run (ed.get(), 2.0);
    shot ("idle");
    return 0;
}
