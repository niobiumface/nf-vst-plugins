// Plays chords through the real OrganumProcessor while the editor animates, and renders the editor into PNGs
// (visual check without a host).
// Usage: organum_snapshot <outDir>            -> organum_<shot>.png at 3x (with scanlines, like in a DAW)
//        organum_snapshot <outDir> --web      -> preview.png (native) for the n-f.pro web preview
//        organum_snapshot <outDir> --anim     -> anim_<name>/f_000.png ... (native, 30 fps, two seconds)
//        organum_snapshot <outDir> --splash   -> splash_NNN.png (native, 20 fps) + splash.wav (the splash sound)
//        organum_snapshot <outDir> --wav      -> <preset>.wav (10 s of every factory preset: a chord with a bass key for 4 s,
//                                                a second chord for 3 s, release; prints limiter/peak/RMS)
//        organum_snapshot <outDir> --pages    -> page_0..3.png (VOICE / PERC / PEDAL / ROTOR, native)
//        organum_snapshot <outDir> --cpu      -> render time of 32 held notes at 48 kHz
#include "../plugins/Organum/Source/PluginProcessor.h"
#include "../plugins/Organum/Source/PluginEditor.h"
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

juce::Image nativeFrame (OrganumEditor& ed)
{
    ed.showScanlines = false;
    const auto big = ed.createComponentSnapshot (ed.getLocalBounds(), true, 1.0f);
    const int s = ed.getPixelScale();
    juce::Image out (juce::Image::RGB, OrganumEditor::W, OrganumEditor::H, false);
    for (int y = 0; y < OrganumEditor::H; ++y)
        for (int x = 0; x < OrganumEditor::W; ++x)
            out.setPixelAt (x, y, big.getPixelAt (x * s + s / 2, y * s + s / 2));
    return out;
}

juce::MidiBuffer chord (std::initializer_list<int> notes, bool on, int vel = 100)
{
    juce::MidiBuffer m;
    int t = 0;
    for (int n : notes)
    {
        m.addEvent (on ? juce::MidiMessage::noteOn (1, n, (juce::uint8) vel) : juce::MidiMessage::noteOff (1, n), t);
        t += 7; // a human chord is not perfectly together
    }
    return m;
}

void play (OrganumProcessor& proc, OrganumEditor* ed, double seconds, juce::AudioBuffer<float>* rec = nullptr, int* written = nullptr,
           const juce::MidiBuffer* first = nullptr)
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

const auto chordA = { 36, 48, 52, 55, 60, 64 };   // C2 + C major
const auto chordB = { 41, 53, 57, 60, 65, 69 };   // F2 + F major
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File outDir (argc > 1 ? juce::String (argv[1]) : juce::File::getCurrentWorkingDirectory().getFullPathName());
    outDir.createDirectory();
    const juce::String opt = argc > 2 ? juce::String (argv[2]) : juce::String();

    OrganumProcessor proc;
    proc.setPlayConfigDetails (0, 2, sr, block);
    proc.prepareToPlay (sr, block);
    auto set = [&] (const char* id, float v)
    {
        auto* p = proc.apvts.getParameter (id);
        p->setValueNotifyingHost (p->convertTo0to1 (v));
    };

    if (opt == "--userpreset")
    {
        // save -> change -> load must restore the values and the name, and the preset must not count as modified
        proc.setCurrentProgram (10);
        set (params::bar1, 5.0f);
        set (params::vibrato, 2.0f);
        const auto f = outDir.getChildFile ("Test Preset.organum");
        const bool saved = proc.saveUserPreset (f);
        set (params::bar1, 0.0f);
        set (params::vibrato, 0.0f);
        const bool modifiedAfterChange = proc.isPresetModified();
        const bool loaded = proc.loadUserPreset (f);
        const float b1 = proc.apvts.getRawParameterValue (params::bar1)->load();
        const float vb = proc.apvts.getRawParameterValue (params::vibrato)->load();
        const bool ok = saved && loaded && modifiedAfterChange && ! proc.isPresetModified() && std::abs (b1 - 5.0f) < 0.01f && std::abs (vb - 2.0f) < 0.01f
                        && proc.getPresetDisplayName() == "Test Preset";
        std::printf ("user preset: saved %d loaded %d bar1 %.2f vib %.0f name '%s' modified %d -> %s\n", saved, loaded, b1, vb,
                     proc.getPresetDisplayName().toRawUTF8(), proc.isPresetModified(), ok ? "OK" : "FAIL");
        f.deleteFile();
        return ok ? 0 : 1;
    }

    if (opt == "--cpu")
    {
        proc.splashPending = false;
        proc.setCurrentProgram (2);
        set (params::celeste, 50.0f);
        set (params::perc, 1.0f);
        proc.prepareToPlay (sr, block);
        juce::MidiBuffer on;
        for (int n = 36; n < 68; ++n) on.addEvent (juce::MidiMessage::noteOn (1, n, (juce::uint8) 100), 0);
        juce::AudioBuffer<float> buf (2, block);
        juce::MidiBuffer midi = on;
        proc.processBlock (buf, midi);
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        const int blocks = 600; // 10 s
        for (int b = 0; b < blocks; ++b) { buf.clear(); juce::MidiBuffer none; proc.processBlock (buf, none); }
        const auto ms = juce::Time::getMillisecondCounterHiRes() - t0;
        std::printf ("32 notes, 10 s of audio rendered in %.1f ms (%.1f %% of one core)\n", ms, ms / 100.0);
        return 0;
    }

    if (opt == "--wav")
    {
        proc.splashPending = false;
        for (int i = 0; i < presets::count; ++i)
        {
            proc.setCurrentProgram (i);
            proc.prepareToPlay (sr, block);
            const int total = (int) (sr * 10.0);
            juce::AudioBuffer<float> rec (2, total);
            rec.clear();
            int written = 0;
            const auto onA = chord (chordA, true), offA = chord (chordA, false), onB = chord (chordB, true), offB = chord (chordB, false);
            play (proc, nullptr, 4.0, &rec, &written, &onA);
            juce::MidiBuffer change = offA;
            for (const auto m : onB) change.addEvent (m.getMessage(), m.samplePosition + 48);
            play (proc, nullptr, 3.0, &rec, &written, &change);
            play (proc, nullptr, 3.0, &rec, &written, &offB);
            const float lim = proc.takeLimiterMin();
            float pk = 0.0f;
            for (int c = 0; c < 2; ++c) pk = std::max (pk, rec.getMagnitude (c, 0, written));
            std::printf ("%-20s limiter %5.1f dB  peak %5.1f dBFS  rms %5.1f dBFS\n", presets::factory[i].name,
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
        std::unique_ptr<OrganumEditor> ed (static_cast<OrganumEditor*> (proc.createEditor()));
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
        const Anim anims[] = { { "full", 2 }, { "gospel", 10 }, { "sermon", 13 }, { "abyss", 15 } };
        for (auto& a : anims)
        {
            proc.setCurrentProgram (a.preset);
            proc.prepareToPlay (sr, block);
            std::unique_ptr<OrganumEditor> ed (static_cast<OrganumEditor*> (proc.createEditor()));
            const auto on = chord (chordA, true);
            play (proc, ed.get(), 1.5, nullptr, nullptr, &on);
            const auto dir = outDir.getChildFile (juce::String ("anim_") + a.name);
            dir.createDirectory();
            for (int f = 0; f < 60; ++f)
            {
                juce::MidiBuffer m;
                if (f == 30) { m = chord (chordA, false); for (const auto e : chord (chordB, true)) m.addEvent (e.getMessage(), e.samplePosition + 48); }
                play (proc, ed.get(), 1.0 / 30.0, nullptr, nullptr, f == 30 ? &m : nullptr);
                writePng (nativeFrame (*ed), dir.getChildFile (juce::String::formatted ("f_%03d.png", f)));
            }
        }
        return 0;
    }

    if (opt == "--web")
    {
        proc.apvts.state.setProperty ("uiScale", 2, nullptr);
        proc.setCurrentProgram (2);
        std::unique_ptr<OrganumEditor> ed (static_cast<OrganumEditor*> (proc.createEditor()));
        const auto on = chord (chordA, true);
        play (proc, ed.get(), 2.6, nullptr, nullptr, &on);
        writePng (nativeFrame (*ed), outDir.getChildFile ("preview.png"));
        return 0;
    }

    if (opt == "--pages")
    {
        proc.apvts.state.setProperty ("uiScale", 2, nullptr);
        const int presetFor[4] = { 4, 10, 15, 11 };
        for (int pg = 0; pg < 4; ++pg)
        {
            proc.setCurrentProgram (presetFor[pg]);
            proc.prepareToPlay (sr, block);
            std::unique_ptr<OrganumEditor> ed (static_cast<OrganumEditor*> (proc.createEditor()));
            ed->setPageForTest (pg);
            const auto on = chord (chordA, true);
            play (proc, ed.get(), 2.6, nullptr, nullptr, &on);
            writePng (nativeFrame (*ed), outDir.getChildFile (juce::String::formatted ("page_%d.png", pg)));
        }
        return 0;
    }

    struct Shot { const char* name; int preset; bool bypass; bool silent; };
    const Shot shots[] = { { "silent", 0, false, true }, { "init", 0, false, false }, { "full", 2, false, false }, { "celeste", 4, false, false },
                           { "gospel", 10, false, false }, { "sermon", 13, false, false }, { "abyss", 15, false, false },
                           { "bypass", 2, true, false } };
    for (auto& s : shots)
    {
        proc.setCurrentProgram (s.preset);
        set (params::bypass, s.bypass ? 1.0f : 0.0f);
        proc.prepareToPlay (sr, block);
        std::unique_ptr<OrganumEditor> ed (static_cast<OrganumEditor*> (proc.createEditor()));
        const auto on = chord (chordA, true);
        play (proc, ed.get(), 2.6, nullptr, nullptr, s.silent ? nullptr : &on);
        ed->showScanlines = true;
        const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        writePng (img, outDir.getChildFile (juce::String ("organum_") + s.name + ".png"));
    }
    set (params::bypass, 0.0f);
    return 0;
}
