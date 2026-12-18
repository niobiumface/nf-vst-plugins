#pragma once
#include <vector>
#include <map>
#include "Params.h"

/** Factory bank: INIT + 150 presets in six banks of 25 (BASS, LEAD, PAD, PLUCK, BRASS, FX).
    Every bank has five hand-made archetypes; each comes in five takes: as made, DARK (closed, more drift and
    character), WIDE (more unison, detune, spread, open), BITE (feedback, drive, envelope) and SHIFT (other filter
    type, the waveform nudged, more LFO). A preset only lists what differs from the parameter defaults.
    Order is permanent once released (hosts store the index). */
namespace presets
{
struct Preset
{
    juce::String name;
    int bank = -1; // -1 = INIT, else index into bankNames
    std::map<juce::String, float> values; // overrides (parameter units); everything else = default
    std::array<uint32_t, 3> seeds { 1, 2, 3 };
};

inline const juce::StringArray bankNames { "BASS", "LEAD", "PAD", "PLUCK", "BRASS", "FX" };

namespace detail
{
using V = std::map<juce::String, float>;

// filter type indices (params::filterTypeNames)
enum { L12 = 0, L24, LP, BP, HP, NOTCH, PEAK, COMB, FORM };
// octave choice index: 3 = 0
constexpr float octM2 = 1.0f, octM1 = 2.0f, octP1 = 4.0f, octP2 = 5.0f;
constexpr float sine = 0.0f, tri = 1.0f, saw = 2.0f, rect = 3.0f, pulse = 4.0f;
constexpr float C4 = 261.63f;

JUCE_BEGIN_IGNORE_WARNINGS_MSVC (4244) // integer literals in the tables
inline const V archetypes[6][5] = {
    // ---------------- BASS
    {
        { { "voice_mode", 1 }, { "glide", 0.04f }, { "h1_shape", saw }, { "h1_level", 80 }, { "h2_shape", rect }, { "h2_oct", octM1 }, { "h2_level", 55 }, { "h2_fine", -4 },
          { "sub_level", 40 }, { "fla_type", L24 }, { "fla_cutoff", 220 }, { "fla_reso", 35 }, { "fla_env", 55 }, { "fla_key", 30 }, { "fla_drive", 25 },
          { "fenv_a", 0.002f }, { "fenv_d", 0.28f }, { "fenv_s", 10 }, { "fenv_r", 0.15f }, { "amp_a", 0.002f }, { "amp_d", 0.5f }, { "amp_s", 85 }, { "amp_r", 0.12f }, { "amp_vel", 30 } },
        { { "voice_mode", 2 }, { "glide", 0.06f }, { "h1_uni", 5 }, { "h1_detune", 40 }, { "h1_spread", 30 }, { "h1_level", 75 }, { "h2_uni", 5 }, { "h2_detune", 45 }, { "h2_fine", 9 },
          { "h2_level", 70 }, { "sub_level", 35 }, { "sub_wave", 1 }, { "fla_type", L24 }, { "fla_cutoff", 380 }, { "fla_reso", 15 }, { "fla_env", 15 }, { "fla_drive", 30 },
          { "lfo_rate", 0.3f }, { "lfo_cut", 10 }, { "amp_a", 0.005f }, { "amp_s", 100 }, { "amp_r", 0.2f } },
        { { "voice_mode", 1 }, { "h1_shape", sine }, { "h1_oct", octM1 }, { "h1_level", 0 }, { "h2_shape", saw }, { "h2_level", 85 }, { "h2_fm", 45 }, { "h3_shape", rect }, { "h3_oct", octM1 },
          { "h3_level", 40 }, { "h3_filter", 0 }, { "fla_type", LP }, { "fla_cutoff", 900 }, { "fla_reso", 45 }, { "fla_env", 40 }, { "fla_fm", 25 }, { "lfo_rate", 2.5f }, { "lfo_cut", 30 },
          { "feedback", 25 }, { "sub_level", 30 }, { "amp_s", 90 }, { "amp_r", 0.15f } },
        { { "voice_mode", 1 }, { "h1_shape", rect }, { "h1_oct", octM1 }, { "h1_level", 0 }, { "h2_shape", saw }, { "h2_sync", 1 }, { "h2_semi", 7 }, { "h2_level", 85 },
          { "h3_shape", sine }, { "h3_oct", octM1 }, { "h3_level", 50 }, { "h3_filter", 0 }, { "fla_type", L24 }, { "fla_cutoff", 500 }, { "fla_reso", 25 }, { "fla_env", 60 },
          { "fenv_d", 0.18f }, { "fenv_s", 0 }, { "amp_d", 0.4f }, { "amp_s", 70 }, { "amp_r", 0.1f }, { "feedback", 15 } },
        { { "h1_shape", sine }, { "h1_oct", octM1 }, { "h1_level", 85 }, { "h2_shape", tri }, { "h2_level", 40 }, { "sub_level", 50 }, { "sub_wave", 1 }, { "fla_type", L12 },
          { "fla_cutoff", 300 }, { "fla_env", 50 }, { "fla_reso", 10 }, { "fla_drive", 40 }, { "amp_a", 0.001f }, { "amp_d", 1.2f }, { "amp_s", 0 }, { "amp_r", 0.3f },
          { "fenv_d", 0.25f }, { "fenv_s", 0 } },
    },
    // ---------------- LEAD
    {
        { { "voice_mode", 2 }, { "glide", 0.08f }, { "h1_uni", 3 }, { "h1_detune", 20 }, { "h1_level", 75 }, { "h2_shape", rect }, { "h2_fine", 6 }, { "h2_pw", 40 }, { "h2_level", 60 },
          { "fla_type", L24 }, { "fla_cutoff", 1800 }, { "fla_reso", 30 }, { "fla_env", 35 }, { "fla_key", 60 }, { "lfo_rate", 5.5f }, { "lfo_pitch", 12 },
          { "amp_a", 0.01f }, { "amp_s", 90 }, { "amp_r", 0.3f }, { "feedback", 20 } },
        { { "voice_mode", 1 }, { "glide", 0.05f }, { "h1_level", 0 }, { "h2_sync", 1 }, { "h2_semi", 12 }, { "h2_level", 85 }, { "h3_shape", rect }, { "h3_fine", -8 }, { "h3_level", 40 },
          { "h3_filter", 0 }, { "fla_type", L24 }, { "fla_cutoff", 3200 }, { "fla_reso", 30 }, { "fla_env", 25 }, { "fla_drive", 30 }, { "lfo_rate", 0.4f }, { "lfo_shape", 1 },
          { "feedback", 30 }, { "amp_s", 90 } },
        { { "h1_uni", 7 }, { "h1_detune", 35 }, { "h1_spread", 70 }, { "h1_blend", 70 }, { "h1_level", 80 }, { "h2_oct", octP1 }, { "h2_uni", 3 }, { "h2_detune", 20 }, { "h2_level", 35 },
          { "fla_type", LP }, { "fla_cutoff", 5000 }, { "fla_reso", 15 }, { "fla_env", 20 }, { "amp_r", 0.4f }, { "lfo_pitch", 6 } },
        { { "h1_shape", sine }, { "h1_oct", octP1 }, { "h1_level", 0 }, { "h2_shape", sine }, { "h2_level", 80 }, { "h2_fm", 35 }, { "h3_shape", tri }, { "h3_level", 40 }, { "h3_fm", 15 },
          { "h3_filter", 0 }, { "fla_type", LP }, { "fla_cutoff", 8000 }, { "fla_reso", 10 }, { "fla_env", 0 }, { "amp_a", 0.002f }, { "amp_d", 0.9f }, { "amp_s", 60 }, { "amp_r", 0.5f },
          { "lfo_rate", 5 }, { "lfo_pitch", 10 } },
        { { "voice_mode", 2 }, { "glide", 0.1f }, { "h1_shape", pulse }, { "h1_pw", 60 }, { "h1_pwm", 35 }, { "h1_level", 80 }, { "h2_shape", rect }, { "h2_oct", octM1 }, { "h2_level", 45 },
          { "fla_type", L12 }, { "fla_cutoff", 2400 }, { "fla_reso", 45 }, { "fla_env", 30 }, { "lfo_rate", 4.5f }, { "lfo_shape", 1 }, { "feedback", 15 }, { "amp_s", 90 } },
    },
    // ---------------- PAD
    {
        { { "h1_uni", 6 }, { "h1_detune", 30 }, { "h1_spread", 80 }, { "h1_level", 70 }, { "h2_fine", 7 }, { "h2_uni", 4 }, { "h2_detune", 30 }, { "h2_level", 55 },
          { "h3_shape", rect }, { "h3_pw", 30 }, { "h3_pwm", 40 }, { "h3_oct", octP1 }, { "h3_level", 30 }, { "h3_filter", 0 }, { "fla_type", L12 }, { "fla_cutoff", 2200 }, { "fla_reso", 10 },
          { "fla_env", 10 }, { "fla_key", 40 }, { "amp_a", 0.8f }, { "amp_d", 1 }, { "amp_s", 85 }, { "amp_r", 1.6f }, { "fenv_a", 1.2f }, { "fenv_d", 2 }, { "fenv_s", 60 },
          { "lfo_rate", 0.25f }, { "lfo_shape", 1 }, { "h1_drift", 40 }, { "h2_drift", 40 }, { "h3_drift", 40 } },
        { { "h1_uni", 5 }, { "h1_detune", 20 }, { "h1_level", 70 }, { "h2_shape", pulse }, { "h2_pwm", 30 }, { "h2_level", 40 }, { "fla_type", FORM }, { "fla_cutoff", 900 }, { "fla_reso", 40 },
          { "fla_env", 0 }, { "fla_key", 0 }, { "lfo_rate", 0.2f }, { "lfo_cut", 25 }, { "amp_a", 1.2f }, { "amp_s", 90 }, { "amp_r", 2 }, { "noise_level", 10 }, { "noise_color", 1 },
          { "noise_filter", 0 } },
        { { "h1_shape", tri }, { "h1_uni", 4 }, { "h1_detune", 25 }, { "h1_level", 60 }, { "h2_oct", octP1 }, { "h2_level", 30 }, { "noise_level", 20 }, { "noise_filter", 0 },
          { "fla_type", COMB }, { "fla_cutoff", C4 }, { "fla_key", 100 }, { "fla_reso", 70 }, { "fla_env", 0 }, { "flb_on", 1 }, { "flb_type", LP }, { "flb_cutoff", 4000 },
          { "amp_a", 0.5f }, { "amp_s", 90 }, { "amp_r", 2.5f } },
        { { "h1_uni", 3 }, { "h1_level", 60 }, { "h2_shape", sine }, { "h2_semi", 7 }, { "h2_ring", 50 }, { "h2_level", 50 }, { "h3_shape", tri }, { "h3_oct", octM1 }, { "h3_level", 40 },
          { "h3_filter", 0 }, { "fla_type", L24 }, { "fla_cutoff", 700 }, { "fla_reso", 35 }, { "fla_env", 25 }, { "fenv_a", 2 }, { "fenv_d", 3 }, { "fenv_s", 40 },
          { "lfo_rate", 0.1f }, { "lfo_cut", 20 }, { "feedback", 15 }, { "amp_a", 1.5f }, { "amp_s", 90 }, { "amp_r", 3 } },
        { { "filter_route", 2 }, { "h1_uni", 5 }, { "h1_level", 70 }, { "h2_shape", rect }, { "h2_pwm", 40 }, { "h2_level", 55 }, { "h2_filter", 1 }, { "h3_shape", tri }, { "h3_oct", octP1 },
          { "h3_level", 35 }, { "fla_type", L24 }, { "fla_cutoff", 1200 }, { "fla_reso", 20 }, { "flb_on", 1 }, { "flb_type", BP }, { "flb_cutoff", 1500 }, { "flb_reso", 50 },
          { "flb_env", 20 }, { "lfo_rate", 0.3f }, { "lfo_cut", 15 }, { "amp_a", 0.6f }, { "amp_s", 90 }, { "amp_r", 2 } },
    },
    // ---------------- PLUCK
    {
        { { "h1_uni", 3 }, { "h1_detune", 15 }, { "h1_level", 75 }, { "h2_shape", rect }, { "h2_fine", 5 }, { "h2_level", 50 }, { "fla_type", L24 }, { "fla_cutoff", 600 }, { "fla_reso", 35 },
          { "fla_env", 70 }, { "fenv_a", 0.001f }, { "fenv_d", 0.22f }, { "fenv_s", 0 }, { "fenv_r", 0.2f }, { "amp_a", 0.001f }, { "amp_d", 0.6f }, { "amp_s", 0 }, { "amp_r", 0.3f } },
        { { "h1_shape", tri }, { "h1_level", 40 }, { "noise_level", 55 }, { "noise_filter", 0 }, { "fla_type", COMB }, { "fla_cutoff", C4 }, { "fla_key", 100 }, { "fla_reso", 92 },
          { "fla_env", 0 }, { "amp_a", 0.001f }, { "amp_d", 1.5f }, { "amp_s", 0 }, { "amp_r", 0.8f } },
        { { "h1_shape", sine }, { "h1_oct", octP1 }, { "h1_level", 0 }, { "h2_shape", sine }, { "h2_level", 80 }, { "h2_fm", 55 }, { "fla_type", LP }, { "fla_cutoff", 1200 }, { "fla_reso", 20 },
          { "fla_env", 60 }, { "fenv_d", 0.15f }, { "fenv_s", 0 }, { "amp_d", 0.5f }, { "amp_s", 0 }, { "amp_r", 0.4f } },
        { { "h1_level", 0 }, { "h2_sync", 1 }, { "h2_semi", 19 }, { "h2_level", 80 }, { "fla_type", L24 }, { "fla_cutoff", 900 }, { "fla_reso", 30 }, { "fla_env", 65 }, { "fenv_d", 0.18f },
          { "fenv_s", 0 }, { "amp_d", 0.45f }, { "amp_s", 0 }, { "amp_r", 0.3f } },
        { { "h1_shape", sine }, { "h1_level", 70 }, { "h2_shape", sine }, { "h2_semi", 19 }, { "h2_ring", 70 }, { "h2_level", 50 }, { "h3_shape", tri }, { "h3_oct", octP2 }, { "h3_level", 25 },
          { "h3_filter", 0 }, { "fla_type", LP }, { "fla_cutoff", 9000 }, { "fla_env", 0 }, { "amp_a", 0.001f }, { "amp_d", 2.2f }, { "amp_s", 0 }, { "amp_r", 1.5f } },
    },
    // ---------------- BRASS
    {
        { { "h1_uni", 3 }, { "h1_detune", 18 }, { "h1_level", 75 }, { "h2_fine", -6 }, { "h2_level", 65 }, { "fla_type", L24 }, { "fla_cutoff", 900 }, { "fla_reso", 15 }, { "fla_env", 55 },
          { "fla_vel", 40 }, { "fenv_a", 0.06f }, { "fenv_d", 0.5f }, { "fenv_s", 45 }, { "fenv_r", 0.3f }, { "amp_a", 0.04f }, { "amp_d", 0.3f }, { "amp_s", 85 }, { "amp_r", 0.3f },
          { "lfo_rate", 5 }, { "lfo_pitch", 6 } },
        { { "h1_uni", 3 }, { "h1_detune", 18 }, { "h1_level", 75 }, { "h2_fine", -6 }, { "h2_level", 65 }, { "fla_type", L24 }, { "fla_cutoff", 1000 }, { "fla_reso", 20 }, { "fla_env", 55 },
          { "fla_drive", 20 }, { "fenv_a", 0.01f }, { "fenv_d", 0.25f }, { "fenv_s", 25 }, { "amp_a", 0.005f }, { "amp_d", 0.35f }, { "amp_s", 60 }, { "amp_r", 0.2f }, { "feedback", 10 } },
        { { "h1_uni", 5 }, { "h1_detune", 25 }, { "h1_spread", 60 }, { "h1_level", 70 }, { "h2_shape", rect }, { "h2_pw", 45 }, { "h2_pwm", 15 }, { "h2_level", 45 }, { "fla_type", L12 },
          { "fla_cutoff", 1100 }, { "fla_reso", 20 }, { "fla_env", 45 }, { "fenv_a", 0.12f }, { "fenv_d", 0.8f }, { "fenv_s", 55 }, { "amp_a", 0.1f }, { "amp_s", 90 }, { "amp_r", 0.5f } },
        { { "h1_level", 50 }, { "h2_sync", 1 }, { "h2_semi", 5 }, { "h2_level", 55 }, { "fla_type", L24 }, { "fla_cutoff", 1200 }, { "fla_env", 50 }, { "fla_reso", 20 }, { "fenv_a", 0.05f },
          { "fenv_d", 0.4f }, { "fenv_s", 40 }, { "amp_a", 0.03f }, { "amp_s", 90 }, { "amp_r", 0.3f }, { "feedback", 15 } },
        { { "h1_uni", 3 }, { "h1_level", 75 }, { "h2_oct", octM1 }, { "h2_level", 40 }, { "fla_type", FORM }, { "fla_cutoff", 500 }, { "fla_reso", 35 }, { "fla_env", 30 }, { "fla_key", 20 },
          { "fenv_a", 0.08f }, { "fenv_d", 0.5f }, { "fenv_s", 40 }, { "amp_a", 0.05f }, { "amp_s", 90 }, { "amp_r", 0.35f } },
    },
    // ---------------- FX
    {
        { { "noise_level", 95 }, { "noise_filter", 0 }, { "h1_uni", 9 }, { "h1_detune", 80 }, { "h1_level", 55 }, { "fla_type", BP }, { "fla_cutoff", 400 }, { "fla_reso", 60 },
          { "fla_env", 80 }, { "fla_key", 0 }, { "fenv_a", 4 }, { "fenv_d", 2 }, { "fenv_s", 100 }, { "fenv_r", 2 }, { "amp_a", 3 }, { "amp_s", 100 }, { "amp_r", 3 }, { "lfo_rate", 8 },
          { "lfo_cut", 10 } },
        { { "noise_level", 100 }, { "noise_color", 3 }, { "noise_filter", 0 }, { "h1_shape", sine }, { "h1_oct", octM2 }, { "h1_level", 50 }, { "h1_drift", 100 }, { "h1_char", 100 },
          { "fla_type", COMB }, { "fla_cutoff", 110 }, { "fla_reso", 85 }, { "fla_key", 0 }, { "fla_env", 0 }, { "lfo_rate", 0.1f }, { "lfo_shape", 4 }, { "lfo_cut", 40 }, { "amp_a", 0.5f },
          { "amp_s", 100 }, { "amp_r", 3 } },
        { { "h1_level", 22 }, { "h1_semi", 5 }, { "h2_shape", sine }, { "h2_fm", 90 }, { "h2_level", 42 }, { "h2_semi", -7 }, { "h3_shape", rect }, { "h3_fm", 70 }, { "h3_ring", 40 },
          { "h3_level", 28 }, { "h3_filter", 0 }, { "feedback", 30 }, { "fla_type", L24 }, { "fla_cutoff", 3000 }, { "fla_reso", 45 }, { "fla_drive", 25 }, { "lfo_rate", 6 },
          { "lfo_shape", 4 }, { "lfo_cut", 50 }, { "amp_s", 100 }, { "amp_r", 1 } },
        { { "h1_level", 55 }, { "lfo_shape", 1 }, { "lfo_rate", 0.5f }, { "lfo_pitch", 60 }, { "fla_type", PEAK }, { "fla_cutoff", 2000 }, { "fla_reso", 55 }, { "fla_env", 0 },
          { "lfo_cut", 40 }, { "amp_a", 0.02f }, { "amp_s", 100 }, { "amp_r", 0.8f }, { "feedback", 20 } },
        { { "h1_shape", pulse }, { "h1_level", 50 }, { "h1_pwm", 80 }, { "h2_shape", pulse }, { "h2_level", 50 }, { "h2_sync", 1 }, { "h2_semi", 3 }, { "h2_fm", 30 }, { "h3_ring", 80 },
          { "h3_level", 40 }, { "h3_filter", 0 }, { "noise_level", 40 }, { "noise_color", 2 }, { "noise_filter", 0 }, { "fla_type", FORM }, { "fla_cutoff", 1500 }, { "fla_reso", 60 },
          { "fla_env", 0 }, { "lfo_rate", 0.7f }, { "lfo_cut", 60 }, { "amp_a", 0.3f }, { "amp_s", 100 }, { "amp_r", 1.5f }, { "feedback", 15 } },
    },
};

JUCE_END_IGNORE_WARNINGS_MSVC

inline const char* const names[6][25] = {
    { "VENOM ROOT", "REESE COIL", "GROWL OF III", "SNAP JAW", "DEEP NEST", "BLACK MUD", "SWAMP REESE", "BURIED FANG", "BLIND SYNC", "TAR PIT",
      "SCALE GRIND", "WIDE COIL", "FORKED TONGUE", "CAVE KICK", "LAKE OF LERNA", "IRON BELLY", "SPINE SAW", "MOLAR", "STONE SNAP", "FEVER SUB",
      "SHED SKIN", "SLITHER", "BITE THE WIRE", "CHOKE", "HEADLESS SUB" },
    { "THREE THROATS", "SCREAM SYNC", "GILDED SWARM", "GLASS FANG", "PULSE TONGUE", "HISS LINE", "RUST SYNC", "MIRROR SCALES", "COLD BELL", "NARROW PATH",
      "ACID SPIT", "SYNC SERPENT", "CROWN OF SAWS", "STING", "LANTERN WORM", "TORCH SONG", "SEVERED SCREAM", "BRIGHT VENOM", "CHIME COIL", "WHIP",
      "HYDRA SOLO", "HEADHUNTER", "OUROBOROS", "TOOTH AND NAIL", "LAST HEAD" },
    { "CAVE BREATH", "CHOIR OF SCALES", "DRIPPING LIGHT", "RING OF LERNA", "TWIN DARKNESS", "SLEEPING HYDRA", "MOSS CHOIR", "DEEP WATER", "UNDERTOW", "DUSK SPLIT",
      "SUNBEAM", "HOLLOW HYMN", "GLASS CAVERN", "GREEN ECLIPSE", "WIDE NEST", "SMOKE WALLS", "SWAMP PRAYER", "VENOM RAIN", "CORRODED", "BITTER TWINS",
      "COLD BLOOD", "VOWELS IN STONE", "STALACTITE", "SHEDDING", "AFTER THE BATTLE" },
    { "FANG PLUCK", "DRIPSTONE", "VENOM BELL", "SNAPPER", "GLASS SCALE", "DAMP STRING", "CAVE HARP", "TAR DROP", "DULL SYNC", "DARK CHIME",
      "BRIGHT FANG", "WATER HARP", "SILVER SPIT", "SYNC SPARK", "CRYSTAL EYE", "BITE PLUCK", "GRIT HARP", "HOT METAL", "SPLINTER", "ANVIL",
      "CLAW", "STRING OF TEETH", "EMERALD FM", "SKIP", "CATACOMB KEYS" },
    { "HYDRA HORNS", "STAB OF III", "ARMY OF HEADS", "SYNC FANFARE", "THROAT VOWEL", "MOSSY HORNS", "DARK STAB", "MARCH OF SCALES", "RUST FANFARE", "OWW",
      "GOLDEN HORNS", "BRIGHT STAB", "WIDE SECTION", "SHINE SYNC", "YAWN", "BLARE", "BITING STAB", "WAR HORNS", "SNARL SYNC", "ROAR",
      "BRASS SERPENT", "SPIT STAB", "SHAPE SHIFT", "GLIDE SYNC", "WAH OF THE DEEP" },
    { "RISING VENOM", "CRACKLE CAVE", "THREE HEAD CHAOS", "SIREN OF LERNA", "HYDRA HISS", "DEEP RISER", "EMBER DRIP", "DARK MACHINE", "LOW SIREN", "GHOST HISS",
      "WIDE RISER", "GLITTER FLOOR", "WIDE CHAOS", "WAILING WALL", "STEAM VENT", "STORM RISER", "FIRE CRACKLE", "FEEDBACK BEAST", "SCREAM SIREN", "ACID BREATH",
      "SHIFTING SANDS", "DRIP MACHINE", "MUTATION", "SPIRAL", "REGROWTH" },
};

inline float get (const V& v, const char* id, float fallback) { auto it = v.find (id); return it != v.end() ? it->second : fallback; }

inline void take (V& v, int t, int bank)
{
    auto clampSet = [&] (const char* id, float x, float lo, float hi) { v[id] = juce::jlimit (lo, hi, x); };
    auto scaleCut = [&] (const char* id, float base, float f) { clampSet (id, get (v, id, base) * f, 20.0f, 20000.0f); };
    const bool combA = (int) get (v, "fla_type", L24) == COMB;
    switch (t)
    {
        case 1: // DARK
            if (! combA) scaleCut ("fla_cutoff", 1800.0f, 0.6f);
            scaleCut ("flb_cutoff", 6000.0f, 0.6f);
            clampSet ("fla_reso", get (v, "fla_reso", 20) + 10.0f, 0, 95);
            for (auto h : { "h1_", "h2_", "h3_" })
            {
                clampSet ((juce::String (h) + "char").toRawUTF8(), get (v, (juce::String (h) + "char").toRawUTF8(), 30) + 25.0f, 0, 100);
                clampSet ((juce::String (h) + "drift").toRawUTF8(), get (v, (juce::String (h) + "drift").toRawUTF8(), 20) + 20.0f, 0, 100);
            }
            clampSet ("amp_r", get (v, "amp_r", 0.25f) * 1.3f, 0.001f, 12.0f);
            if (bank == 0) clampSet ("sub_level", get (v, "sub_level", 0) + 15.0f, 0, 100);
            break;
        case 2: // WIDE
            if (! combA) scaleCut ("fla_cutoff", 1800.0f, 1.5f);
            for (auto h : { "h1_", "h2_", "h3_" })
            {
                const juce::String p (h);
                if (get (v, (p + "level").toRawUTF8(), p == "h1_" ? 80.0f : 0.0f) <= 0.0f) continue;
                const float minUni = bank == 0 ? 3.0f : 4.0f;
                clampSet ((p + "uni").toRawUTF8(), std::max (get (v, (p + "uni").toRawUTF8(), 1), minUni), 1, 16);
                clampSet ((p + "detune").toRawUTF8(), get (v, (p + "detune").toRawUTF8(), 25) + 12.0f, 0, 100);
                clampSet ((p + "spread").toRawUTF8(), bank == 0 ? 40.0f : get (v, (p + "spread").toRawUTF8(), 60) + 25.0f, 0, 100);
                if (bank == 0) break; // basses: only the first sounding head widens
            }
            break;
        case 3: // BITE
            clampSet ("feedback", get (v, "feedback", 0) + 20.0f, 0, 60);
            clampSet ("fla_drive", get (v, "fla_drive", 0) + 25.0f, 0, 100);
            for (auto lv : { "h1_level", "h2_level", "h3_level" }) // feedback and drive add level: give it back
                if (v.count (lv) || juce::String (lv) == "h1_level") v[lv] = get (v, lv, 80.0f) * 0.75f;
            clampSet ("fla_env", get (v, "fla_env", 35) + 15.0f, -100, 100);
            clampSet ("fla_reso", get (v, "fla_reso", 20) + 10.0f, 0, 95);
            break;
        case 4: // SHIFT
        {
            const int ty = (int) get (v, "fla_type", L24);
            const int nt = ty == L24 ? LP : ty == L12 ? L24 : ty == LP ? L12 : ty == FORM ? BP : ty == BP ? FORM : ty == PEAK ? NOTCH : ty;
            v["fla_type"] = (float) nt;
            if (nt == FORM && ! v.count ("fla_cutoff")) v["fla_cutoff"] = 900.0f;
            clampSet ("h1_shape", get (v, "h1_shape", 2) + 0.5f, 0, 4);
            clampSet ("lfo_cut", get (v, "lfo_cut", 0) + 15.0f, -100, 100);
            clampSet ("lfo_rate", get (v, "lfo_rate", 5) * 1.5f, 0.05f, 30.0f);
            break;
        }
        default: break;
    }
}

inline uint32_t seedFor (int preset, int head)
{
    uint32_t h = (uint32_t) preset * 2654435761u + (uint32_t) head * 40503u + 0x51ed27u;
    h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
    return h | 1u;
}
} // namespace detail

inline const std::vector<Preset>& bank()
{
    static const std::vector<Preset> b = []
    {
        std::vector<Preset> v;
        Preset init;
        init.name = "INIT";
        for (int h = 0; h < 3; ++h) init.seeds[(size_t) h] = detail::seedFor (0, h);
        v.push_back (init);
        for (int bk = 0; bk < 6; ++bk)
            for (int j = 0; j < 25; ++j)
            {
                Preset p;
                p.name = detail::names[bk][j];
                p.bank = bk;
                p.values = detail::archetypes[bk][j % 5];
                detail::take (p.values, j / 5, bk);
                const int idx = (int) v.size();
                for (int h = 0; h < 3; ++h) p.seeds[(size_t) h] = detail::seedFor (idx, h);
                v.push_back (std::move (p));
            }
        return v;
    }();
    return b;
}

inline int count() { return (int) bank().size(); }
} // namespace presets
