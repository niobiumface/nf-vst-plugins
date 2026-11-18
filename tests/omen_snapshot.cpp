// Fires events through the real OmenProcessor while the editor animates and renders the editor into PNGs
// (visual check without a host).
// Usage: omen_snapshot <outDir>            -> omen_<shot>.png at 3x (with scanlines, like in a DAW)
//        omen_snapshot <outDir> --web      -> preview.png (native 344x200)
//        omen_snapshot <outDir> --anim     -> anim_<name>/f_000.png ... (native, 30 fps)
//        omen_snapshot <outDir> --splash   -> splash_NNN.png (native, 20 fps) + splash.wav
//        omen_snapshot <outDir> --wav      -> preset_NN.wav for every preset (one event + tail), prints peak / RMS
//        omen_snapshot <outDir> --lock     -> host-locked riser over a fake transport: prints when the slam lands
#include "../plugins/Omen/Source/PluginProcessor.h"
#include "../plugins/Omen/Source/PluginEditor.h"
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

void writeWav (const juce::AudioBuffer<float>& buf, int n, const juce::File& f)
{
    f.deleteFile();
    juce::WavAudioFormat fmt;
    std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (new juce::FileOutputStream (f), sr, 2, 24, {}, 0));
    w->writeFromAudioSampleBuffer (buf, 0, n);
}

juce::Image nativeFrame (OmenEditor& ed)
{
    ed.showScanlines = false;
    const auto big = ed.createComponentSnapshot (ed.getLocalBounds(), true, 1.0f);
    const int s = ed.getPixelScale();
    juce::Image out (juce::Image::RGB, OmenEditor::W, OmenEditor::H, false);
    for (int y = 0; y < OmenEditor::H; ++y)
        for (int x = 0; x < OmenEditor::W; ++x)
            out.setPixelAt (x, y, big.getPixelAt (x * s + s / 2, y * s + s / 2));
    return out;
}

/** Fake host transport. */
struct FakeHead : juce::AudioPlayHead
{
    double bpm = 120.0, ppq = 0.0;
    bool playing = false;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setBpm (bpm);
        p.setPpqPosition (ppq);
        p.setIsPlaying (playing);
        p.setTimeSignature (TimeSignature { 4, 4 });
        return p;
    }
};

void run (OmenProcessor& proc, OmenEditor* ed, double seconds, juce::AudioBuffer<float>* capture = nullptr, int* written = nullptr)
{
    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;
    for (int b = 0; b < (int) std::lround (seconds * 60.0); ++b)
    {
        proc.processBlock (buf, midi);
        if (capture != nullptr && *written + block <= capture->getNumSamples())
        {
            for (int c = 0; c < 2; ++c) capture->copyFrom (c, *written, buf, c, 0, block);
            *written += block;
        }
        if (ed != nullptr) ed->advanceForTest (1.0f / 60.0f);
    }
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File outDir (argc > 1 ? juce::String (argv[1]) : juce::File::getCurrentWorkingDirectory().getFullPathName());
    outDir.createDirectory();
    const juce::String opt = argc > 2 ? juce::String (argv[2]) : juce::String();

    OmenProcessor proc;
    proc.setPlayConfigDetails (0, 2, sr, block);
    proc.prepareToPlay (sr, block);
    auto set = [&] (const char* id, float v)
    {
        auto* p = proc.apvts.getParameter (id);
        p->setValueNotifyingHost (p->convertTo0to1 (v));
    };

    if (opt == "--splash")
    {
        proc.apvts.state.setProperty ("uiScale", 2, nullptr);
        std::unique_ptr<OmenEditor> ed (static_cast<OmenEditor*> (proc.createEditor()));
        juce::AudioBuffer<float> wav (2, (int) (sr * 4.0));
        wav.clear();
        juce::AudioBuffer<float> buf (2, block);
        juce::MidiBuffer midi;
        int frame = 0, written = 0;
        for (int b = 0; b < 4 * 60; ++b)
        {
            proc.processBlock (buf, midi);
            for (int c = 0; c < 2; ++c) wav.copyFrom (c, written, buf, c, 0, block);
            written += block;
            ed->advanceForTest (1.0f / 60.0f);
            if (b % 3 == 0)
                writePng (nativeFrame (*ed), outDir.getChildFile (juce::String::formatted ("splash_%03d.png", frame++)));
        }
        writeWav (wav, written, outDir.getChildFile ("splash.wav"));
        return 0;
    }

    proc.splashPending = false; // regular shots without the splash

    if (opt == "--wav")
    {
        for (int i = 0; i < presets::count; ++i)
        {
            proc.setCurrentProgram (i);
            proc.prepareToPlay (sr, block);
            const auto& pr = presets::factory[i];
            const double len = params::lengthBars[pr.length] * 4.0 * 0.5; // 120 bpm
            juce::AudioBuffer<float> wav (2, (int) (sr * (len + 6.0)));
            wav.clear();
            int written = 0;
            proc.fire();
            run (proc, nullptr, len + 5.0, &wav, &written);
            float peak = 0.0f;
            double sum = 0.0;
            for (int c = 0; c < 2; ++c)
                for (int s = 0; s < written; ++s) { const float v = wav.getSample (c, s); peak = std::max (peak, std::abs (v)); sum += v * v; }
            const double rms = std::sqrt (sum / (2.0 * written));
            const auto f = outDir.getChildFile (juce::String::formatted ("preset_%02d.wav", i));
            writeWav (wav, written, f);
            std::printf ("%-20s peak %6.1f dB  rms %6.1f dB  %s\n", pr.name, juce::Decibels::gainToDecibels (peak, -100.0f),
                         juce::Decibels::gainToDecibels ((float) rms, -100.0f), f.getFileName().toRawUTF8());
        }
        return 0;
    }

    if (opt == "--lock")
    {
        // riser of 2 bars, host-locked every 4 bars at 120 bpm: the slam must land on bar 5 (ppq 16 = 8.0 s)
        FakeHead head;
        head.playing = true;
        proc.setPlayHead (&head);
        proc.setCurrentProgram (0);
        set (params::length, 3.0f);
        set (params::cycle, 1.0f);
        set (params::space, 0.0f);
        proc.prepareToPlay (sr, block);
        juce::AudioBuffer<float> buf (2, block);
        juce::MidiBuffer midi;
        proc.apvts.state.setProperty ("uiScale", 2, nullptr);
        std::unique_ptr<OmenEditor> ed (static_cast<OmenEditor*> (proc.createEditor()));
        uint32_t hits = 0, trig = 0;
        const int lat = proc.getLatencySamples();
        const double bb = block / sr * 2.0; // beats per block
        double ppq = 0.0;
        for (int b = 0; b < 60 * 18; ++b)
        {
            if (b == 60 * 11) { ppq = 13.0; std::printf ("-- jump to ppq 13 (inside the second riser)\n"); }
            head.ppq = ppq;
            proc.processBlock (buf, midi);
            ed->advanceForTest (1.0f / 60.0f);
            if (b == 435) writePng (nativeFrame (*ed), outDir.getChildFile ("lock_countdown.png"));
            const auto h = proc.meters.hits.load(), t = proc.meters.triggers.load();
            if (t != trig) { std::printf ("trigger in block %.3f..%.3f (phase now %.3f)\n", ppq, ppq + bb, proc.meters.phase.load()); trig = t; }
            if (h != hits) { std::printf ("slam in block %.3f..%.3f (latency %d samples)\n", ppq, ppq + bb, lat); hits = h; }
            ppq += bb;
        }
        proc.setPlayHead (nullptr);
        return 0;
    }

    struct Shot { const char* name; int preset; double at; };
    const Shot shots[] = { { "idle", 0, -1.0 },
                           { "riser_half", 0, 4.0 }, { "riser_top", 1, 14.5 }, { "riser_slam", 3, 4.05 },
                           { "downlifter", 4, 0.6 }, { "impact", 6, 0.12 }, { "reverse", 10, 3.7 }, { "siren", 13, 3.0 },
                           { "shepard", 14, 6.0 }, { "gap", 16, 7.7 } };

    if (opt == "--render")
    {
        for (int i : { 0, 6, 14, 16 })
        {
            proc.setCurrentProgram (i);
            const auto f = proc.renderToWav();
            std::printf ("%s (%lld bytes)\n", f.getFullPathName().toRawUTF8(), (long long) f.getSize());
        }
        return 0;
    }

    if (opt == "--cpu")
    {
        // DSP cost per preset: 20 s of audio with an event every 2 s
        juce::AudioBuffer<float> buf (2, 256);
        juce::MidiBuffer midi;
        for (int i = 0; i < presets::count; ++i)
        {
            proc.setCurrentProgram (i);
            proc.prepareToPlay (sr, 256);
            const int blocks = (int) (sr * 20.0 / 256.0);
            const auto t0 = juce::Time::getHighResolutionTicks();
            for (int b = 0; b < blocks; ++b)
            {
                if (b % (int) (sr * 2.0 / 256.0) == 0) proc.fire();
                proc.processBlock (buf, midi);
            }
            const double sec = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0);
            std::printf ("%-20s %5.2f %% of one core\n", presets::factory[i].name, 100.0 * sec / 20.0);
        }
        return 0;
    }

    if (opt == "--web")
    {
        proc.apvts.state.setProperty ("uiScale", 2, nullptr);
        proc.setCurrentProgram (1);
        std::unique_ptr<OmenEditor> ed (static_cast<OmenEditor*> (proc.createEditor()));
        run (proc, ed.get(), 0.5);
        proc.fire();
        run (proc, ed.get(), 13.0);
        writePng (nativeFrame (*ed), outDir.getChildFile ("preview.png"));
        return 0;
    }

    if (opt == "--anim")
    {
        proc.apvts.state.setProperty ("uiScale", 2, nullptr);
        struct Anim { const char* name; int preset; double seconds; };
        const Anim anims[] = { { "build", 3, 5.5 }, { "impact", 6, 2.5 }, { "siren", 13, 4.0 }, { "down", 4, 4.5 } };
        for (auto& a : anims)
        {
            proc.setCurrentProgram (a.preset);
            proc.prepareToPlay (sr, block);
            std::unique_ptr<OmenEditor> ed (static_cast<OmenEditor*> (proc.createEditor()));
            run (proc, ed.get(), 1.0);
            proc.fire();
            const auto dir = outDir.getChildFile (juce::String ("anim_") + a.name);
            dir.createDirectory();
            for (int f = 0; f < (int) (a.seconds * 30.0); ++f)
            {
                run (proc, ed.get(), 2.0 / 60.0);
                writePng (nativeFrame (*ed), dir.getChildFile (juce::String::formatted ("f_%03d.png", f)));
            }
        }
        return 0;
    }

    for (auto& s : shots)
    {
        proc.setCurrentProgram (s.preset);
        proc.prepareToPlay (sr, block);
        std::unique_ptr<OmenEditor> ed (static_cast<OmenEditor*> (proc.createEditor()));
        run (proc, ed.get(), 1.0);
        if (s.at >= 0.0)
        {
            proc.fire();
            run (proc, ed.get(), s.at);
        }
        ed->showScanlines = true;
        const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        writePng (img, outDir.getChildFile (juce::String ("omen_") + s.name + ".png"));
    }
    return 0;
}
