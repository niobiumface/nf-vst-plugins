// Runs the real ObeliskProcessor (a drone needs no input) while the editor animates, and renders the editor
// into PNGs (visual check without a host).
// Usage: obelisk_snapshot <outDir>            -> obelisk_<shot>.png at 3x (with scanlines, like in a DAW)
//        obelisk_snapshot <outDir> --web      -> preview.png (native 320x184) for the n-f.pro web preview
//        obelisk_snapshot <outDir> --anim     -> anim_<name>/f_000.png ... (native, 30 fps, two seconds)
//        obelisk_snapshot <outDir> --stages   -> stage_u<U>_d<D>.png (unrest x depth grid, native)
//        obelisk_snapshot <outDir> --splash   -> splash_NNN.png (native, 20 fps) + splash.wav (the splash sound)
//        obelisk_snapshot <outDir> --wav      -> <preset>.wav (12 s of every factory preset: drone presets get a MIDI note
//                                                change at 8 s, play/latch presets hold two notes for 8 s, then release)
//        obelisk_snapshot <outDir> --pages    -> page_0..3.png (LAYERS / VOICE / FILTER / MOTION, native)
#include "../plugins/Obelisk/Source/PluginProcessor.h"
#include "../plugins/Obelisk/Source/PluginEditor.h"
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

void writeWav (const juce::AudioBuffer<float>& buf, int numSamples, const juce::File& f)
{
    f.deleteFile();
    juce::WavAudioFormat wavFmt;
    std::unique_ptr<juce::AudioFormatWriter> w (wavFmt.createWriterFor (new juce::FileOutputStream (f), sr, 2, 24, {}, 0));
    w->writeFromAudioSampleBuffer (buf, 0, numSamples);
    std::printf ("%s\n", f.getFullPathName().toRawUTF8());
}

juce::Image nativeFrame (ObeliskEditor& ed)
{
    ed.showScanlines = false;
    const auto big = ed.createComponentSnapshot (ed.getLocalBounds(), true, 1.0f);
    const int s = ed.getPixelScale();
    juce::Image out (juce::Image::RGB, ObeliskEditor::W, ObeliskEditor::H, false);
    for (int y = 0; y < ObeliskEditor::H; ++y)
        for (int x = 0; x < ObeliskEditor::W; ++x)
            out.setPixelAt (x, y, big.getPixelAt (x * s + s / 2, y * s + s / 2));
    return out;
}

bool isPlayMode (ObeliskProcessor& proc) { return proc.apvts.getRawParameterValue (params::mode)->load() > 0.5f; }

void play (ObeliskProcessor& proc, ObeliskEditor* ed, double seconds, juce::AudioBuffer<float>* rec = nullptr, int* written = nullptr,
           juce::MidiBuffer* first = nullptr)
{
    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;
    for (int b = 0; b < (int) (seconds * 60.0); ++b)
    {
        buf.clear();
        midi.clear();
        if (b == 0 && first != nullptr) midi = *first;
        proc.processBlock (buf, midi);
        if (rec != nullptr && *written + block <= rec->getNumSamples())
        {
            for (int c = 0; c < 2; ++c) rec->copyFrom (c, *written, buf, c, 0, block);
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

    ObeliskProcessor proc;
    proc.setPlayConfigDetails (0, 2, sr, block);
    proc.prepareToPlay (sr, block);
    auto set = [&] (const char* id, float v)
    {
        auto* p = proc.apvts.getParameter (id);
        p->setValueNotifyingHost (p->convertTo0to1 (v));
    };

    if (opt == "--wav")
    {
        proc.splashPending = false;
        for (int i = 0; i < presets::count; ++i)
        {
            proc.setCurrentProgram (i);
            proc.prepareToPlay (sr, block);
            const int total = (int) (sr * 12.0);
            juce::AudioBuffer<float> rec (2, total);
            rec.clear();
            int written = 0;
            juce::MidiBuffer on, off;
            on.addEvent (juce::MidiMessage::noteOn (1, 48, (juce::uint8) 100), 0);
            on.addEvent (juce::MidiMessage::noteOn (1, 55, (juce::uint8) 80), 0);
            const bool playMode = isPlayMode (proc);
            play (proc, nullptr, 8.0, &rec, &written, playMode ? &on : nullptr);
            // drone: a MIDI note retunes (glides); play/latch: release the keys
            juce::AudioBuffer<float> buf (2, block);
            juce::MidiBuffer midi;
            if (playMode) { midi.addEvent (juce::MidiMessage::noteOff (1, 48), 0); midi.addEvent (juce::MidiMessage::noteOff (1, 55), 0); }
            else midi.addEvent (juce::MidiMessage::noteOn (1, 41, (juce::uint8) 100), 0);
            buf.clear();
            proc.processBlock (buf, midi);
            for (int c = 0; c < 2; ++c) rec.copyFrom (c, written, buf, c, 0, block);
            written += block;
            play (proc, nullptr, 4.0, &rec, &written);
            const float lim = proc.takeLimiterMin();
            float pk = 0.0f;
            for (int c = 0; c < 2; ++c) pk = std::max (pk, rec.getMagnitude (c, 0, written));
            std::printf ("%-20s limiter %5.1f dB  peak %.1f dBFS  rms %.1f dBFS\n", presets::factory[i].name,
                         juce::Decibels::gainToDecibels (lim), juce::Decibels::gainToDecibels (pk),
                         juce::Decibels::gainToDecibels (rec.getRMSLevel (0, 0, written)));
            writeWav (rec, written, outDir.getChildFile (juce::String (presets::factory[i].name).replaceCharacter (' ', '_').toLowerCase() + ".wav"));
        }
        return 0;
    }

    if (opt == "--splash")
    {
        proc.apvts.state.setProperty ("uiScale", 2, nullptr);
        proc.setCurrentProgram (1);
        std::unique_ptr<ObeliskEditor> ed (static_cast<ObeliskEditor*> (proc.createEditor()));
        juce::AudioBuffer<float> wav (2, (int) (sr * 4.0));
        wav.clear();
        int frame = 0, written = 0;
        for (int b = 0; b < 4 * 60; ++b)
        {
            play (proc, ed.get(), 1.0 / 60.0, &wav, &written);
            if (b % 3 == 0)
                writePng (nativeFrame (*ed), outDir.getChildFile (juce::String::formatted ("splash_%03d.png", frame++)));
        }
        writeWav (wav, written, outDir.getChildFile ("splash.wav"));
        return 0;
    }
    proc.splashPending = false; // regular shots without the splash

    if (opt == "--anim")
    {
        proc.apvts.state.setProperty ("uiScale", 2, nullptr);
        struct Anim { const char* name; int preset; };
        const Anim anims[] = { { "monolith", 1 }, { "choir", 3 }, { "blacksun", 5 }, { "restless", 7 }, { "storm", 9 } };
        for (auto& a : anims)
        {
            proc.setCurrentProgram (a.preset);
            proc.prepareToPlay (sr, block);
            std::unique_ptr<ObeliskEditor> ed (static_cast<ObeliskEditor*> (proc.createEditor()));
            play (proc, ed.get(), 4.0);
            const auto dir = outDir.getChildFile (juce::String ("anim_") + a.name);
            dir.createDirectory();
            for (int f = 0; f < 60; ++f)
            {
                play (proc, ed.get(), 1.0 / 30.0);
                writePng (nativeFrame (*ed), dir.getChildFile (juce::String::formatted ("f_%03d.png", f)));
            }
        }
        return 0;
    }

    if (opt == "--stages")
    {
        proc.apvts.state.setProperty ("uiScale", 2, nullptr);
        for (int u : { 0, 50, 100 })
            for (int d : { 0, 50, 100 })
            {
                proc.setCurrentProgram (0);
                set (params::unrest, (float) u);
                set (params::depth, (float) d);
                proc.prepareToPlay (sr, block);
                std::unique_ptr<ObeliskEditor> ed (static_cast<ObeliskEditor*> (proc.createEditor()));
                play (proc, ed.get(), 4.1);
                writePng (nativeFrame (*ed), outDir.getChildFile (juce::String::formatted ("stage_u%03d_d%03d.png", u, d)));
            }
        return 0;
    }

    if (opt == "--web")
    {
        proc.apvts.state.setProperty ("uiScale", 2, nullptr);
        proc.setCurrentProgram (1);
        std::unique_ptr<ObeliskEditor> ed (static_cast<ObeliskEditor*> (proc.createEditor()));
        play (proc, ed.get(), 4.1);
        writePng (nativeFrame (*ed), outDir.getChildFile ("preview.png"));
        return 0;
    }

    if (opt == "--pages")
    {
        proc.apvts.state.setProperty ("uiScale", 2, nullptr);
        for (int pg = 0; pg < 4; ++pg)
        {
            proc.setCurrentProgram (pg == 3 ? 11 : 10);
            proc.prepareToPlay (sr, block);
            std::unique_ptr<ObeliskEditor> ed (static_cast<ObeliskEditor*> (proc.createEditor()));
            ed->setPageForTest (pg);
            play (proc, ed.get(), 5.1);
            writePng (nativeFrame (*ed), outDir.getChildFile (juce::String::formatted ("page_%d.png", pg)));
        }
        return 0;
    }

    struct Shot { const char* name; int preset; bool bypass; };
    const Shot shots[] = { { "init", 0, false }, { "monolith", 1, false }, { "choir", 3, false }, { "desert", 4, false },
                           { "blacksun", 5, false }, { "restless", 7, false }, { "storm", 9, false }, { "bells", 10, false },
                           { "pulse", 11, false }, { "heldbreath", 12, false }, { "ritual", 13, false }, { "glass", 14, false },
                           { "bypass", 1, true } };
    for (auto& s : shots)
    {
        proc.setCurrentProgram (s.preset);
        set (params::bypass, s.bypass ? 1.0f : 0.0f);
        proc.prepareToPlay (sr, block);
        std::unique_ptr<ObeliskEditor> ed (static_cast<ObeliskEditor*> (proc.createEditor()));
        juce::MidiBuffer on;
        on.addEvent (juce::MidiMessage::noteOn (1, 45, (juce::uint8) 100), 0);
        play (proc, ed.get(), 4.1, nullptr, nullptr, &on);
        int act = 0;
        for (auto& e : proc.meters.slotEnv) act += e.load() > 0.01f ? 1 : 0;
        std::printf ("%s: %d voices sounding\n", s.name, act);
        ed->showScanlines = true;
        const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        writePng (img, outDir.getChildFile (juce::String ("obelisk_") + s.name + ".png"));
    }
    set (params::bypass, 0.0f);
    return 0;
}
