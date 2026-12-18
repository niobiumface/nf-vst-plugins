// Plays notes through the real HydraProcessor while the editor animates and renders the editor into PNGs
// (visual check without a host).
// Usage: hydra_snapshot <outDir>            -> hydra_<shot>.png at 3x (with scanlines, like in a DAW)
//        hydra_snapshot <outDir> --web      -> preview.png (native 400x250)
//        hydra_snapshot <outDir> --anim     -> anim_f_NNN.png (native, 30 fps): play, sever head II, regrow it
//        hydra_snapshot <outDir> --scenes   -> scene_<bass|lead|pad|pluck|fx>/f_NNN.png (native, 30 fps, 2 s)
//        hydra_snapshot <outDir> --splash   -> splash_NNN.png (native, 20 fps) + splash.wav
//        hydra_snapshot <outDir> --wav      -> preset_NNN.wav for every preset (a short phrase), prints peak / RMS
//        hydra_snapshot <outDir> --cpu      -> worst-case CPU (8 voices, 3 heads x 16 unison, both filters)
#include "../plugins/Hydra/Source/PluginProcessor.h"
#include "../plugins/Hydra/Source/PluginEditor.h"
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
    std::unique_ptr<juce::OutputStream> os (new juce::FileOutputStream (f));
    auto w = fmt.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (2).withBitsPerSample (24));
    w->writeFromAudioSampleBuffer (buf, 0, n);
}

juce::Image nativeFrame (HydraEditor& ed)
{
    ed.showScanlines = false;
    const auto big = ed.createComponentSnapshot (ed.getLocalBounds(), true, 1.0f);
    const int s = ed.getPixelScale();
    juce::Image out (juce::Image::RGB, HydraEditor::W, HydraEditor::H, false);
    for (int y = 0; y < HydraEditor::H; ++y)
        for (int x = 0; x < HydraEditor::W; ++x)
            out.setPixelAt (x, y, big.getPixelAt (x * s + s / 2, y * s + s / 2));
    return out;
}

struct Player
{
    HydraProcessor& proc;
    juce::AudioBuffer<float> buf { 2, block };
    juce::MidiBuffer pending;

    void on (int note, float vel = 0.8f) { pending.addEvent (juce::MidiMessage::noteOn (1, note, vel), 0); }
    void off (int note) { pending.addEvent (juce::MidiMessage::noteOff (1, note), 0); }

    void run (HydraEditor* ed, double seconds, juce::AudioBuffer<float>* capture = nullptr, int* written = nullptr)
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
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File outDir (argc > 1 ? juce::String (argv[1]) : juce::File::getCurrentWorkingDirectory().getFullPathName());
    outDir.createDirectory();
    const juce::String opt = argc > 2 ? juce::String (argv[2]) : juce::String();

    HydraProcessor proc;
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
        std::unique_ptr<HydraEditor> ed (static_cast<HydraEditor*> (proc.createEditor()));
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
            juce::AudioBuffer<float> wav (2, (int) (sr * 6.0));
            wav.clear();
            int written = 0;
            const bool monoBank = pr.bank == 0 || pr.bank == 1;
            if (monoBank)
            {
                const int base = pr.bank == 0 ? 36 : 60;
                const int seq[] = { 0, 7, 12, 10, 0 };
                for (int n : seq) { pl.on (base + n); pl.run (nullptr, 0.4, &wav, &written); pl.off (base + n); pl.run (nullptr, 0.08, &wav, &written); }
                pl.run (nullptr, 1.5, &wav, &written);
            }
            else
            {
                for (int n : { 48, 55, 60, 64 }) pl.on (n, 0.85f);
                pl.run (nullptr, pr.bank == 3 ? 0.6 : 2.5, &wav, &written);
                for (int n : { 48, 55, 60, 64 }) pl.off (n);
                pl.run (nullptr, 3.0, &wav, &written);
            }
            float peak = 0.0f;
            double sum = 0.0;
            for (int c = 0; c < 2; ++c)
                for (int s = 0; s < written; ++s) { const float v = wav.getSample (c, s); peak = std::max (peak, std::abs (v)); sum += v * v; }
            const double rms = std::sqrt (sum / (2.0 * written));
            const auto f = outDir.getChildFile (juce::String::formatted ("preset_%03d.wav", i));
            writeWav (wav, written, f);
            std::printf ("%3d %-28s peak %6.1f dB  rms %6.1f dB\n", i, proc.getProgramName (i).toRawUTF8(),
                         juce::Decibels::gainToDecibels (peak, -100.0f), juce::Decibels::gainToDecibels ((float) rms, -100.0f));
        }
        return 0;
    }

    if (opt == "--cpu")
    {
        for (int h = 0; h < 3; ++h)
        {
            set (params::headId (h, "uni"), 16.0f);
            set (params::headId (h, "level"), 70.0f);
            set (params::headId (h, "shape"), 2.5f);
            set (params::headId (h, "fm"), 30.0f);
            set (params::headId (h, "sync"), h == 1 ? 1.0f : 0.0f);
        }
        set (params::filterId (1, "on"), 1.0f);
        set (params::filterId (1, "type"), 8.0f);
        set (params::subLevel, 50.0f);
        set (params::noiseLevel, 30.0f);
        set (params::feedback, 30.0f);
        set (params::ampS, 100.0f);
        for (int n : { 36, 43, 48, 52, 55, 60, 64, 67 }) pl.on (n);
        pl.run (nullptr, 0.2);
        const double seconds = 10.0;
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        pl.run (nullptr, seconds);
        const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
        std::printf ("worst case: %.1f ms for %.0f s of audio = %.1f %% of one core\n", ms, seconds, ms / (seconds * 10.0));
        // typical: 4 voices, unison 3 / 1 / 1
        proc.setCurrentProgram (0);
        set (params::headId (0, "uni"), 3.0f);
        set (params::headId (1, "level"), 50.0f);
        for (int n : { 36, 43, 48, 52, 55, 60, 64, 67 }) pl.off (n);
        pl.run (nullptr, 1.0);
        for (int n : { 48, 52, 55, 60 }) pl.on (n);
        const auto t1 = juce::Time::getMillisecondCounterHiRes();
        pl.run (nullptr, seconds);
        const double ms2 = juce::Time::getMillisecondCounterHiRes() - t1;
        std::printf ("typical (4 voices, 2 heads, uni 3+1): %.1f %% of one core\n", ms2 / (seconds * 10.0));
        return 0;
    }

    const bool web = opt == "--web";
    proc.apvts.state.setProperty ("uiScale", web ? 2 : 3, nullptr);
    std::unique_ptr<HydraEditor> ed (static_cast<HydraEditor*> (proc.createEditor()));

    auto shot = [&] (const juce::String& name)
    {
        if (web) return;
        ed->showScanlines = true;
        writePng (ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f), outDir.getChildFile ("hydra_" + name + ".png"));
    };

    // --scenes: one bank archetype each (native, 30 fps, 2 s after a 1 s warm-up) -> scene_<name>/f_NNN.png
    if (opt == "--scenes")
    {
        struct Scene { const char* name; int preset; std::vector<int> notes; double every; };
        const Scene scenes[] = { { "bass", 1, { 36 }, 0.5 }, { "lead", 26, { 60, 67 }, 1.0 }, { "pad", 51, { 48, 55, 60, 63 }, 0.0 },
                                 { "pluck", 76, { 60, 64, 67 }, 0.5 }, { "fx", 126, { 48 }, 0.0 } };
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
        proc.setCurrentProgram (1 + 25 + 0); // a lead
        int frame = 0;
        auto frames = [&] (double sec)
        {
            for (int b = 0; b < (int) (sec * 60.0); ++b)
            {
                pl.run (ed.get(), 1.0 / 60.0);
                if (b % 2 == 0) writePng (nativeFrame (*ed), outDir.getChildFile (juce::String::formatted ("anim_f_%03d.png", frame++)));
            }
        };
        pl.on (60); pl.on (67);
        frames (1.0);
        proc.sever (1, true);
        frames (1.5);
        proc.regrow (1);
        frames (1.5);
        return 0;
    }

    // a saw / rect patch with FM, sync and ring so every animation shows
    proc.setCurrentProgram (0);
    set (params::headId (0, "uni"), 5.0f);
    set (params::headId (0, "detune"), 40.0f);
    set (params::headId (1, "level"), 65.0f);
    set (params::headId (1, "shape"), 3.0f);
    set (params::headId (1, "pw"), 35.0f);
    set (params::headId (1, "fm"), 30.0f);
    set (params::headId (2, "level"), 45.0f);
    set (params::headId (2, "shape"), 0.6f);
    set (params::headId (2, "sync"), 1.0f);
    set (params::headId (2, "semi"), 7.0f);
    set (params::headId (2, "ring"), 30.0f);
    set (params::filterId (0, "reso"), 55.0f);
    set (params::filterId (1, "on"), 1.0f);
    set (params::ampS, 90.0f);
    for (int n : { 48, 55, 60, 64 }) pl.on (n);
    pl.run (ed.get(), 1.2);

    if (web)
    {
        writePng (nativeFrame (*ed), outDir.getChildFile ("preview.png"));
        return 0;
    }
    ed->setPageForTest (HydraEditor::pageHeads, 0);
    pl.run (ed.get(), 0.3);
    shot ("heads");
    ed->setPageForTest (HydraEditor::pageMix, 0);
    pl.run (ed.get(), 0.3);
    shot ("mix");
    ed->setPageForTest (HydraEditor::pageFilter, 0);
    pl.run (ed.get(), 0.3);
    shot ("filter");
    ed->setPageForTest (HydraEditor::pageMod, 0);
    pl.run (ed.get(), 0.3);
    shot ("mod");
    proc.sever (1, true);
    ed->setPageForTest (HydraEditor::pageHeads, 1);
    pl.run (ed.get(), 1.5);
    shot ("severed");
    for (int n : { 48, 55, 60, 64 }) pl.off (n);
    set (params::filterId (0, "cutoff"), 200.0f);
    pl.run (ed.get(), 1.5);
    shot ("dark");
    return 0;
}
