#pragma once
#include <juce_core/juce_core.h>
#include <map>
#include <vector>

/** Factory presets: overrides on top of the parameter defaults + the factory table of each oscillator.
    Tables: 0 BASIC SHAPES, 1 PULSE WIDTH, 2 HARMONIC SWEEP, 3 VOWELS, 4 SYNC SWEEP, 5 FOLDER, 6 BELLS, 7 GROWL,
    8 DIGITAL, 9 CHOIR, 10 GRAVE, 11 SPECTRAL COMB, 12 SINE. Values are in parameter units (choices = index). */
namespace presets
{
struct Preset
{
    juce::String name;
    int bank = -1;
    int tableA = 0, tableB = 3;
    std::map<juce::String, float> values;
};

inline const juce::StringArray bankNames { "BASS", "LEAD", "PAD", "PLUCK", "KEYS", "VOX", "DRONE", "FX" };

namespace src { enum { off = 0, lfo1, lfo2, menv, fenv, vel, wheel, key, rnd, pressure }; }
namespace dst { enum { off = 0, posA, posB, posAB, w1A, w2A, w1B, w2B, pitch, pitchA, pitchB, lvlA, lvlB, cut1, cut2, cut12, reso, shiftA, shiftB, tilt, blur, pan, sub, noise }; }
namespace warp { enum { off = 0, bend, sync, fold, formant, mirror, quant, pwm, fm }; }
namespace flt { enum { l12 = 0, l24, lp, bp, hp, notch, peak }; }

namespace detail
{
    using V = std::map<juce::String, float>;

    inline void mod (V& v, int slot, int s, int d, float amt)
    {
        const auto p = "m" + juce::String (slot) + "_";
        v[p + "src"] = (float) s; v[p + "dst"] = (float) d; v[p + "amt"] = amt;
    }

    inline std::vector<Preset> build()
    {
        std::vector<Preset> b;
        b.push_back ({ "INIT", -1, 0, 3, {} });
        auto add = [&] (int bank, const char* name, int ta, int tb, V v) { b.push_back ({ name, bank, ta, tb, std::move (v) }); };
        constexpr int BASS = 0, LEAD = 1, PAD = 2, PLUCK = 3, KEYS = 4, VOX = 5, DRONE = 6, FX = 7;

        // ---- BASS
        { V v { { "a_pos", 10 }, { "b_on", 0 }, { "sub_level", 60 }, { "f1_type", flt::l24 }, { "f1_cutoff", 380 }, { "f1_reso", 25 }, { "f1_env", 45 },
                { "fenv_d", 0.35f }, { "fenv_s", 10 }, { "amp_s", 90 }, { "amp_r", 0.12f }, { "voice_mode", 2 }, { "glide", 0.04f } };
          add (BASS, "GRAVE SUB", 0, 3, v); }
        { V v { { "a_pos", 20 }, { "b_pos", 70 }, { "b_level", 40 }, { "b_oct", -1 }, { "f1_cutoff", 700 }, { "f1_reso", 35 }, { "f1_env", 40 }, { "f1_drive", 30 },
                { "lfo1_rate", 2.5f }, { "lfo1_retrig", 1 }, { "amp_r", 0.15f }, { "voice_mode", 1 } };
          mod (v, 1, src::lfo1, dst::posA, 45); add (BASS, "BONE GROWL", 7, 0, v); }
        { V v { { "a_pos", 0 }, { "b_level", 60 }, { "b_oct", -1 }, { "f1_type", flt::l12 }, { "f1_cutoff", 2500 }, { "f1_env", 20 }, { "menv_d", 0.4f },
                { "amp_r", 0.15f }, { "voice_mode", 1 } };
          mod (v, 1, src::menv, dst::posA, 70); add (BASS, "SYNC MARROW", 4, 12, v); }
        { V v { { "a_pos", 30 }, { "a_w1type", warp::fold }, { "a_w1amt", 30 }, { "b_on", 0 }, { "sub_level", 40 }, { "f1_cutoff", 900 }, { "f1_reso", 20 },
                { "lfo1_rate", 0.4f }, { "amp_r", 0.2f } };
          mod (v, 1, src::lfo1, dst::w1A, 30); add (BASS, "FOLDED CRYPT", 5, 3, v); }
        { V v { { "a_pos", 40 }, { "a_shift", -5 }, { "a_uni", 2 }, { "a_detune", 10 }, { "b_on", 0 }, { "f1_cutoff", 1200 }, { "f1_env", 30 }, { "voice_mode", 1 } };
          mod (v, 1, src::vel, dst::posA, 40); add (BASS, "PHYLACTERY BASS", 3, 3, v); }

        // ---- LEAD
        { V v { { "a_pos", 66 }, { "a_interp", 0 }, { "a_uni", 5 }, { "a_detune", 35 }, { "a_spread", 70 }, { "b_pos", 40 }, { "b_level", 45 }, { "b_oct", 1 },
                { "f1_cutoff", 3000 }, { "f1_reso", 20 }, { "f1_env", 30 }, { "glide", 0.05f }, { "voice_mode", 2 }, { "lfo2_rate", 5.2f }, { "lfo2_retrig", 1 } };
          mod (v, 1, src::lfo2, dst::pitch, 1.5f); mod (v, 2, src::wheel, dst::posA, 30); add (LEAD, "FROST LEAD", 0, 1, v); }
        { V v { { "a_pos", 0 }, { "b_pos", 66 }, { "b_oct", -1 }, { "b_level", 50 }, { "f1_type", flt::l12 }, { "f1_cutoff", 5000 }, { "menv_d", 0.6f }, { "voice_mode", 2 } };
          mod (v, 1, src::menv, dst::posA, 80); mod (v, 2, src::wheel, dst::posA, 40); add (LEAD, "SYNC WRAITH", 4, 0, v); }
        { V v { { "a_w1type", warp::fm }, { "a_w1amt", 40 }, { "b_pos", 33 }, { "b_level", 0 }, { "b_semi", 7 }, { "f1_cutoff", 7000 }, { "menv_d", 0.8f } };
          mod (v, 1, src::menv, dst::w1A, 40); mod (v, 2, src::wheel, dst::w1A, 40); add (LEAD, "FM BANSHEE", 12, 0, v); }
        { V v { { "a_pos", 50 }, { "a_w1type", warp::mirror }, { "a_w1amt", 60 }, { "a_w2type", warp::quant }, { "a_w2amt", 20 }, { "b_on", 0 },
                { "f1_type", flt::lp }, { "f1_cutoff", 6000 }, { "lfo1_rate", 0.2f } };
          mod (v, 1, src::lfo1, dst::posA, 50); add (LEAD, "MIRROR SHARD", 8, 3, v); }
        { V v { { "a_level", 100 }, { "a_w1type", warp::formant }, { "a_w1amt", 30 }, { "b_on", 0 }, { "noise_level", 8 }, { "noise_color", 1 }, { "f1_type", flt::bp },
                { "f1_cutoff", 2000 }, { "f1_reso", 45 }, { "f1_drive", 40 }, { "f1_key", 100 }, { "amp_a", 0.05f }, { "lfo2_rate", 5.5f } };
          mod (v, 1, src::lfo2, dst::pitch, 1); add (LEAD, "GHOST WHISTLE", 12, 3, v); }

        // ---- PAD
        { V v { { "a_pos", 30 }, { "a_uni", 4 }, { "a_detune", 20 }, { "b_pos", 60 }, { "b_level", 50 }, { "b_uni", 3 }, { "drain_amount", 60 }, { "drain_scatter", 30 },
                { "amp_a", 1.2f }, { "amp_r", 3 }, { "f1_type", flt::l12 }, { "f1_cutoff", 4000 }, { "lfo1_rate", 0.07f } };
          mod (v, 1, src::lfo1, dst::posAB, 40); add (PAD, "SOUL DRAIN", 9, 3, v); }
        { V v { { "a_pos", 50 }, { "drain_freeze", 1 }, { "drain_amount", 30 }, { "a_uni", 6 }, { "a_detune", 30 }, { "a_spread", 90 }, { "b_on", 0 },
                { "amp_a", 0.8f }, { "amp_r", 4 }, { "f1_type", flt::l12 }, { "f1_cutoff", 6000 } };
          add (PAD, "FROZEN CHOIR", 9, 3, v); }
        { V v { { "a_pos", 40 }, { "b_pos", 30 }, { "b_level", 50 }, { "b_comb", 40 }, { "a_tilt", -3 }, { "lfo1_rate", 0.05f }, { "lfo1_shape", 5 },
                { "lfo2_rate", 0.11f }, { "lfo2_retrig", 0 }, { "lfo2_shape", 0 }, { "amp_a", 1.5f }, { "amp_r", 4 }, { "f1_cutoff", 5000 } };
          mod (v, 1, src::lfo1, dst::posA, 60); mod (v, 2, src::lfo2, dst::posB, 50); add (PAD, "NECROPOLIS", 2, 11, v); }
        { V v { { "a_pos", 10 }, { "a_blur", 40 }, { "a_uni", 3 }, { "drain_amount", 70 }, { "b_oct", -1 }, { "b_level", 40 }, { "amp_a", 2 }, { "amp_r", 5 } };
          add (PAD, "ASH CATHEDRAL", 6, 12, v); }
        { V v { { "a_level", 100 }, { "a_shift", 5 }, { "a_tilt", -2 }, { "a_uni", 5 }, { "b_on", 0 }, { "noise_level", 5 }, { "f1_type", flt::l12 }, { "f1_cutoff", 2500 },
                { "f1_reso", 30 }, { "amp_a", 0.9f }, { "amp_r", 3 }, { "lfo1_rate", 0.13f } };
          mod (v, 1, src::lfo1, dst::shiftA, 15); add (PAD, "VEIL", 3, 3, v); }

        // ---- PLUCK
        { V v { { "a_pos", 60 }, { "b_on", 0 }, { "f1_cutoff", 800 }, { "f1_env", 60 }, { "fenv_d", 0.3f }, { "fenv_s", 0 }, { "menv_d", 0.25f },
                { "amp_d", 0.5f }, { "amp_s", 0 }, { "amp_r", 0.3f } };
          mod (v, 1, src::menv, dst::posA, -50); add (PLUCK, "RUNE PLUCK", 0, 3, v); }
        { V v { { "a_pos", 0 }, { "b_oct", 1 }, { "b_level", 30 }, { "menv_d", 1.2f }, { "amp_d", 1.5f }, { "amp_s", 0 }, { "amp_r", 1 }, { "f1_cutoff", 9000 } };
          mod (v, 1, src::menv, dst::posA, 60); add (PLUCK, "GLASS BONES", 6, 12, v); }
        { V v { { "a_pos", 30 }, { "a_w1type", warp::quant }, { "a_w1amt", 30 }, { "b_on", 0 }, { "f1_type", flt::lp }, { "f1_cutoff", 3000 }, { "f1_env", 30 },
                { "amp_d", 0.4f }, { "amp_s", 0 }, { "amp_r", 0.2f } };
          mod (v, 1, src::vel, dst::w1A, 50); add (PLUCK, "QUANTIZED TEARS", 10, 3, v); }
        { V v { { "a_pos", 20 }, { "b_oct", 2 }, { "b_level", 20 }, { "menv_d", 0.2f }, { "amp_d", 0.8f }, { "amp_s", 0 }, { "amp_r", 0.6f },
                { "f1_type", flt::l12 }, { "f1_cutoff", 4000 }, { "f1_env", 20 } };
          mod (v, 1, src::menv, dst::posA, 40); add (PLUCK, "KALIMBA OSSUARY", 2, 12, v); }
        { V v { { "a_comb", 60 }, { "a_teeth", 3 }, { "b_on", 0 }, { "f1_on", 0 }, { "menv_d", 0.5f }, { "amp_d", 1 }, { "amp_s", 0 }, { "amp_r", 0.8f } };
          mod (v, 1, src::menv, dst::posA, 80); add (PLUCK, "COMB HARP", 11, 3, v); }

        // ---- KEYS
        { V v { { "a_pos", 20 }, { "a_w1type", warp::bend }, { "a_w1amt", 30 }, { "b_level", 60 }, { "amp_d", 1.5f }, { "amp_s", 30 }, { "amp_r", 0.4f },
                { "f1_type", flt::l12 }, { "f1_cutoff", 3000 }, { "f1_env", 25 } };
          mod (v, 1, src::vel, dst::posA, 30); add (KEYS, "CRYPT EP", 1, 12, v); }
        { V v { { "a_pos", 25 }, { "b_pos", 50 }, { "b_oct", 1 }, { "b_level", 40 }, { "amp_a", 0.01f }, { "amp_s", 100 }, { "amp_r", 0.1f },
                { "lfo2_rate", 6.5f }, { "lfo2_retrig", 0 }, { "f1_cutoff", 9000 } };
          mod (v, 1, src::lfo2, dst::pan, 20); add (KEYS, "BONE ORGAN", 2, 2, v); }
        { V v { { "a_pos", 40 }, { "b_on", 0 }, { "menv_d", 1 }, { "f1_cutoff", 2000 }, { "f1_env", 40 }, { "f1_key", 80 }, { "amp_d", 2.5f }, { "amp_s", 0 }, { "amp_r", 0.5f } };
          mod (v, 1, src::menv, dst::posA, -30); add (KEYS, "VELLUM KEYS", 0, 3, v); }
        { V v { { "a_level", 100 }, { "a_pos", 60 }, { "a_w1type", warp::pwm }, { "a_w1amt", 30 }, { "b_on", 0 }, { "f1_type", flt::bp }, { "f1_cutoff", 1500 }, { "f1_reso", 20 },
                { "f1_drive", 50 }, { "f1_env", 40 }, { "amp_d", 0.6f }, { "amp_s", 45 }, { "amp_r", 0.1f } };
          mod (v, 1, src::vel, dst::w1A, 40); add (KEYS, "WARPED CLAV", 1, 3, v); }
        { V v { { "a_pos", 30 }, { "a_w1type", warp::fm }, { "a_w1amt", 20 }, { "b_semi", 7 }, { "b_oct", 1 }, { "b_level", 0 }, { "amp_d", 3 }, { "amp_s", 0 },
                { "amp_r", 2 }, { "f1_cutoff", 9000 } };
          mod (v, 1, src::vel, dst::w1A, 30); add (KEYS, "TOLLING", 6, 12, v); }

        // ---- VOX
        { V v { { "b_on", 0 }, { "noise_level", 15 }, { "noise_color", 1 }, { "f1_type", flt::bp }, { "f1_cutoff", 1800 }, { "f1_reso", 20 }, { "amp_a", 0.1f },
                { "amp_r", 0.8f }, { "drain_scatter", 20 }, { "drain_amount", 10 }, { "lfo1_rate", 0.4f } };
          mod (v, 1, src::lfo1, dst::posA, 60); add (VOX, "WHISPERING BOOK", 3, 3, v); }
        { V v { { "a_uni", 7 }, { "a_detune", 30 }, { "a_spread", 100 }, { "b_on", 0 }, { "amp_a", 0.6f }, { "amp_r", 2.5f }, { "lfo1_rate", 0.2f }, { "f1_cutoff", 7000 } };
          mod (v, 1, src::lfo1, dst::posA, 40); add (VOX, "CHOIR OF THE DEAD", 9, 3, v); }
        { V v { { "a_level", 100 }, { "a_shift", -6 }, { "a_w1type", warp::sync }, { "a_w1amt", 7 }, { "f1_cutoff", 12000 }, { "b_on", 0 }, { "voice_mode", 2 }, { "glide", 0.08f }, { "lfo1_rate", 0.5f } };
          mod (v, 1, src::lfo1, dst::shiftA, 30); add (VOX, "FORMANT HUNTER", 3, 3, v); }
        { V v { { "a_w1type", warp::formant }, { "a_w1amt", 15 }, { "b_on", 0 }, { "f1_type", flt::l12 }, { "f1_cutoff", 3500 }, { "menv_d", 0.4f } };
          mod (v, 1, src::vel, dst::posA, 70); mod (v, 2, src::menv, dst::posA, 40); add (VOX, "SPEAKING SKULL", 3, 3, v); }
        { V v { { "a_pos", 50 }, { "a_uni", 4 }, { "b_pos", 50 }, { "b_level", 50 }, { "drain_amount", 40 }, { "amp_a", 1 }, { "amp_r", 3 } };
          add (VOX, "VOWEL PAD", 3, 9, v); }

        // ---- DRONE
        { V v { { "a_pos", 70 }, { "a_oct", -1 }, { "a_uni", 5 }, { "drain_freeze", 1 }, { "drain_amount", 80 }, { "drain_scatter", 40 }, { "b_oct", -2 },
                { "b_level", 40 }, { "amp_a", 3 }, { "amp_r", 8 } };
          add (DRONE, "ETERNAL", 2, 12, v); }
        { V v { { "a_pos", 50 }, { "a_comb", 70 }, { "a_teeth", 5 }, { "b_on", 0 }, { "noise_level", 40 }, { "noise_color", 2 }, { "f1_type", flt::bp },
                { "f1_cutoff", 600 }, { "f1_reso", 50 }, { "lfo1_rate", 0.03f }, { "amp_a", 4 }, { "amp_r", 8 } };
          mod (v, 1, src::lfo1, dst::posA, 100); add (DRONE, "GRAVE WIND", 11, 3, v); }
        { V v { { "a_pos", 10 }, { "a_blur", 60 }, { "b_on", 0 }, { "drain_amount", 90 }, { "sub_level", 50 }, { "lfo1_rate", 0.02f }, { "amp_a", 3 }, { "amp_r", 8 } };
          mod (v, 1, src::lfo1, dst::posA, 80); add (DRONE, "PHYLACTERY HUM", 7, 3, v); }
        { V v { { "drain_freeze", 1 }, { "drain_scatter", 80 }, { "a_uni", 8 }, { "a_detune", 15 }, { "a_spread", 100 }, { "a_tilt", -6 }, { "b_on", 0 },
                { "amp_a", 5 }, { "amp_r", 10 } };
          add (DRONE, "FROST VOID", 8, 3, v); }
        { V v { { "a_pos", 20 }, { "a_w1type", warp::fold }, { "a_w1amt", 20 }, { "b_on", 0 }, { "f1_cutoff", 500 }, { "f1_reso", 40 }, { "sub_level", 40 },
                { "lfo1_rate", 0.05f }, { "amp_a", 2 }, { "amp_r", 6 } };
          mod (v, 1, src::lfo1, dst::w1A, 30); add (DRONE, "UNDERCROFT", 5, 3, v); }

        // ---- FX
        { V v { { "a_pos", 0 }, { "b_on", 0 }, { "noise_level", 20 }, { "menv_a", 6 }, { "menv_s", 100 }, { "amp_a", 4 }, { "amp_r", 2 } };
          mod (v, 1, src::menv, dst::posA, 100); mod (v, 2, src::menv, dst::pitch, 50); add (FX, "SOUL RISER", 2, 3, v); }
        { V v { { "a_w1type", warp::quant }, { "a_w1amt", 60 }, { "b_on", 0 }, { "menv_d", 0.3f }, { "amp_d", 0.8f }, { "amp_s", 0 } };
          mod (v, 1, src::menv, dst::pitch, -100); add (FX, "BOOK SLAM", 10, 3, v); }
        { V v { { "a_w1type", warp::quant }, { "a_w1amt", 40 }, { "b_on", 0 }, { "f1_type", flt::bp }, { "f1_cutoff", 2000 }, { "f1_reso", 40 },
                { "lfo2_rate", 8 }, { "lfo2_shape", 4 }, { "lfo2_retrig", 1 }, { "lfo1_rate", 0.3f } };
          mod (v, 1, src::lfo2, dst::posA, 100); mod (v, 2, src::lfo1, dst::cut1, 30); add (FX, "DIGITAL HAUNT", 8, 3, v); }
        { V v { { "a_w1type", warp::mirror }, { "a_w1amt", 50 }, { "b_on", 0 }, { "drain_amount", 30 }, { "lfo1_rate", 3 }, { "lfo1_shape", 1 } };
          mod (v, 1, src::lfo1, dst::posA, 100); add (FX, "SCANNING SPIRIT", 1, 3, v); }
        { V v { { "a_pos", 50 }, { "a_level", 50 }, { "a_w1type", warp::fm }, { "a_w1amt", 60 }, { "noise_level", 60 }, { "f1_type", flt::hp }, { "f1_cutoff", 800 },
                { "amp_d", 1 }, { "amp_s", 0 } };
          mod (v, 1, src::rnd, dst::pitchA, 20); add (FX, "SEANCE STATIC", 6, 0, v); }
        return b;
    }
} // namespace detail

inline const std::vector<Preset>& bank()
{
    static const std::vector<Preset> b = detail::build();
    return b;
}
inline int count() { return (int) bank().size(); }
} // namespace presets
