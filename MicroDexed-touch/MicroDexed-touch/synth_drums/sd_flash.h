/* SPDX-License-Identifier: MPL-2.0 */
/* Where the code of the Synth Drums runs.
 *
 * Teensy 4: code without FLASHMEM is copied to RAM1 (ITCM), in blocks of 32 KB taken from the variables. The about
 * 25 KB of the Synth Drums would cost a whole block (the RAM1 "free for local variables" of teensy_size), so all
 * of its functions are marked SD_CODE and run from flash: the instruction cache keeps the render loops, no
 * glitches were heard. Mark every new function of these files; check after a build that no code of them is left
 * in RAM1: list the sections of each object file of synth_drums (arm-none-eabi-objdump -h, in .pio/build/<env>/src/)
 * and look for ".text": only the Audio library's AudioConnection constructor and the start-up initialiser of
 * synth_drums_glue.cpp (together 52 bytes) may be there.
 * (FLASHMEM itself needs the Arduino headers, which the plain C files of the drum engine do not include.) */
#pragma once
#if defined(__IMXRT1062__)
#define SD_CODE __attribute__((section(".flashmem")))
#else
#define SD_CODE
#endif
