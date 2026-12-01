// MDT: the build of Synth_AMYX's sources, included first by each translation
// unit of src/ (not by the vendored files, not by MDT's adapter).
#pragma once

// stmlib in a namespace of its own: Synth_Braids carries another stmlib copy
// (other contents, its own stmlib::Random::rng_state_), so the same names
// would be duplicate symbols and ODR violations. The include paths keep the
// headers apart (the MI code includes "stmlib/...", Braids "stmlib.h").
#define stmlib stmlib_amyx

// the MI modules' desktop build (as tulipcc's mi.cmake): no STM32 code (asm,
// flash sections) in stmlib
#ifndef TEST
#define TEST 1
#endif

// the Teensy without PSRAM (progmem builds, ~166 KB of heap): modal_res with
// one Part and no reverb RAM, 118 KB at 44.1 kHz instead of 360 KB
// (String+Reverb plays as String; a model change fades out and back in)
#if defined(COMPILE_FOR_PROGMEM) && !defined(AMYX_MODAL_RES_SINGLE_PART)
#define AMYX_MODAL_RES_SINGLE_PART
#define AMYX_MODAL_RES_NO_REVERB
#endif
