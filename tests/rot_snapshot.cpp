// Plays a drum + bass loop through the real RotProcessor while the editor animates, and renders the editor
// into PNGs (visual check without a host).
// Usage: rot_snapshot <outDir>            -> rot_<shot>.png at 3x (with scanlines, like in a DAW)
//        rot_snapshot <outDir> --web      -> preview.png (native 320x184) for the n-f.pro web preview
//        rot_snapshot <outDir> --anim     -> anim_<name>/f_000.png ... (native, 30 fps, one bar)
//        rot_snapshot <outDir> --stages   -> stage_0..7.png (16 ... 1 bit, INIT, native)
//        rot_snapshot <outDir> --splash   -> splash_NNN.png (native, 20 fps) + splash.wav (the splash sound)
#include "../plugins/Rot/Source/PluginProcessor.h"
#include "../plugins/Rot/Source/PluginEditor.h"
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

juce::Image nativeFrame (RotEditor& ed)
{
    ed.showScanlines = false;
    const auto big = ed.createComponentSnapshot (ed.getLocalBounds(), true, 1.0f);
    const int s = ed.getPixelScale();
    juce::Image out (juce::Image::RGB, RotEditor::W, RotEditor::H, false);
    for (int y = 0; y < RotEditor::H; ++y)
        for (int x = 0; x < RotEditor::W; ++x)
            out.setPixelAt (x, y, big.getPixelAt (x * s + s / 2, y * s + s / 2));
    return out;
}

/** 120 bpm loop: kick on every beat, noise snare on 2 and 4, a saw bass on eighths, a soft pad. */
struct Loop
{
    juce::Random rng { 7 };
    double t = 0.0;

    float next()
    {
        const double beat = 0.5, tb = std::fmod (t, beat), te = std::fmod (t, beat * 0.5);
        const int beatIdx = (int) (std::fmod (t, beat * 4.0) / beat);
        t += 1.0 / sr;
        const float kick  = 0.6f * (float) std::exp (-tb * 18.0) * (float) std::sin (6.283185307 * (45.0 + 120.0 * std::exp (-tb * 40.0)) * tb);
        const float snare = (beatIdx == 1 || beatIdx == 3) ? 0.25f * (float) std::exp (-tb * 25.0) * (rng.nextFloat() * 2.0f - 1.0f) : 0.0f;
        const double f = beatIdx == 2 ? 49.0 : 55.0;
        const float bass  = 0.2f * (float) (2.0 * std::fmod (t * f, 1.0) - 1.0) * (float) std::min (1.0, te * 200.0) * (float) std::exp (-te * 4.0);
        const float pad   = 0.12f * (float) std::sin (6.283185307 * 220.0 * t);
        return kick + snare + bass + pad;
    }
};

void play (RotProcessor& proc, RotEditor& ed, Loop& loop, double seconds, bool silent = false)
{
    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;
    for (int b = 0; b < (int) (seconds * 60.0); ++b)
    {
        for (int i = 0; i < block; ++i)
        {
            const float s = silent ? 0.0f : loop.next();
            buf.setSample (0, i, s); buf.setSample (1, i, s);
        }
        proc.processBlock (buf, midi);
        ed.advanceForTest (1.0f / 60.0f);
    }
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File outDir (argc > 1 ? juce::String (argv[1]) : juce::File::getCurrentWorkingDirectory().getFullPathName());
    outDir.createDirectory();
    const juce::String opt = argc > 2 ? juce::String (argv[2]) : juce::String();

    RotProcessor proc;
    proc.setPlayConfigDetails (2, 2, sr, block);
    proc.prepareToPlay (sr, block);
    auto set = [&] (const char* id, float v)
    {
        auto* p = proc.apvts.getParameter (id);
        p->setValueNotifyingHost (p->convertTo0to1 (v));
    };

    if (opt == "--splash")
    {
        proc.apvts.state.setProperty ("uiScale", 2, nullptr);
        proc.setCurrentProgram (2);
        std::unique_ptr<RotEditor> ed (static_cast<RotEditor*> (proc.createEditor()));
        Loop loop;
        // render the splash sound exactly as the processor plays it (input silent)
        juce::AudioBuffer<float> wav (2, (int) (sr * 4.0));
        wav.clear();
        juce::AudioBuffer<float> buf (2, block);
        juce::MidiBuffer midi;
        int frame = 0, written = 0;
        for (int b = 0; b < 4 * 60; ++b)
        {
            buf.clear();
            proc.processBlock (buf, midi);
            for (int c = 0; c < 2; ++c) wav.copyFrom (c, written, buf, c, 0, block);
            written += block;
            ed->advanceForTest (1.0f / 60.0f);
            if (b % 3 == 0)
                writePng (nativeFrame (*ed), outDir.getChildFile (juce::String::formatted ("splash_%03d.png", frame++)));
        }
        const auto f = outDir.getChildFile ("splash.wav");
        f.deleteFile();
        juce::WavAudioFormat wavFmt;
        std::unique_ptr<juce::AudioFormatWriter> w (wavFmt.createWriterFor (new juce::FileOutputStream (f), sr, 2, 24, {}, 0));
        w->writeFromAudioSampleBuffer (wav, 0, written);
        std::printf ("%s\n", f.getFullPathName().toRawUTF8());
        return 0;
    }

    proc.splashPending = false; // regular shots without the splash

    // --anim: one bar of the loop (2 s, native, 30 fps) per preset, after a warm-up bar
    if (opt == "--anim")
    {
        proc.apvts.state.setProperty ("uiScale", 2, nullptr);
        struct Anim { const char* name; int preset; };
        const Anim anims[] = { { "init", 0 }, { "rotting", 2 }, { "gameover", 4 }, { "grave", 7 }, { "onebit", 8 } };
        for (auto& a : anims)
        {
            proc.setCurrentProgram (a.preset);
            proc.prepareToPlay (sr, block);
            std::unique_ptr<RotEditor> ed (static_cast<RotEditor*> (proc.createEditor()));
            Loop loop;
            play (proc, *ed, loop, 4.0);
            const auto dir = outDir.getChildFile (juce::String ("anim_") + a.name);
            dir.createDirectory();
            for (int f = 0; f < 60; ++f)
            {
                play (proc, *ed, loop, 1.0 / 30.0);
                writePng (nativeFrame (*ed), dir.getChildFile (juce::String::formatted ("f_%03d.png", f)));
            }
        }
        return 0;
    }

    // --stages: bit depth lowered step by step (16 ... 1 bit, INIT otherwise), native
    if (opt == "--stages")
    {
        proc.apvts.state.setProperty ("uiScale", 2, nullptr);
        const float b[] = { 16.0f, 12.0f, 10.0f, 8.0f, 6.0f, 4.0f, 2.0f, 1.0f };
        for (int i = 0; i < 8; ++i)
        {
            proc.setCurrentProgram (0);
            set (params::bits, b[i]);
            proc.prepareToPlay (sr, block);
            std::unique_ptr<RotEditor> ed (static_cast<RotEditor*> (proc.createEditor()));
            Loop loop;
            play (proc, *ed, loop, 3.1);
            writePng (nativeFrame (*ed), outDir.getChildFile (juce::String::formatted ("stage_%d.png", i)));
        }
        return 0;
    }

    if (opt == "--web")
    {
        proc.apvts.state.setProperty ("uiScale", 2, nullptr);
        proc.setCurrentProgram (2);
        std::unique_ptr<RotEditor> ed (static_cast<RotEditor*> (proc.createEditor()));
        Loop loop;
        play (proc, *ed, loop, 3.1);
        writePng (nativeFrame (*ed), outDir.getChildFile ("preview.png"));
        return 0;
    }

    struct Shot { const char* name; int preset; float bits; bool bypass; };
    const Shot shots[] = { { "fresh", 1, -1.0f, false }, { "init", 0, -1.0f, false }, { "rotting", 2, -1.0f, false },
                           { "gameover", 4, -1.0f, false }, { "grave", 7, -1.0f, false }, { "onebit", 8, -1.0f, false },
                           { "parallel", 9, -1.0f, false }, { "bypass", 2, -1.0f, true } };
    for (auto& s : shots)
    {
        proc.setCurrentProgram (s.preset);
        set (params::bypass, s.bypass ? 1.0f : 0.0f);
        std::unique_ptr<RotEditor> ed (static_cast<RotEditor*> (proc.createEditor()));
        Loop loop;
        play (proc, *ed, loop, 3.1);
        ed->showScanlines = true;
        const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        writePng (img, outDir.getChildFile (juce::String ("rot_") + s.name + ".png"));
    }
    set (params::bypass, 0.0f);
    return 0;
}
