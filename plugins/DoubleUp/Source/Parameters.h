#pragma once

#include "JucePreamble.h"

namespace du
{
juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

inline constexpr const char* idDouble = "double";
inline constexpr const char* idTight = "tight";
inline constexpr const char* idWidth = "width";
inline constexpr const char* idVoices = "voices";
inline constexpr const char* idTone = "tone";
inline constexpr const char* idAir = "air";
inline constexpr const char* idMode = "mode";
inline constexpr const char* idOct = "oct";
inline constexpr const char* idMix = "mix";
inline constexpr const char* idIn = "in";
inline constexpr const char* idOut = "out";
inline constexpr const char* idBypass = "bypass";
} // namespace du
