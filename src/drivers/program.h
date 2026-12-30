#ifndef _GAME_TIGER_PROGRAM_H
#define _GAME_TIGER_PROGRAM_H

#include <stdint.h>

// Starts the firmware and the programs in the slot from each other, see engine/applink.h.
// Tests replace this.

// Restarts the chip and runs the program in the slot. Its volume is 0 to 256. The
// firmware passes 0 or APP_CONTINUE as the value, a program what it wants to know
// when it starts again.
void startProgram(int volume, uint32_t value);

// For the firmware: call this first in main. Does not return if the program was asked
// for. Returns true if one has just ended.
bool handleProgramNote();

// For a program: what startProgram passed as the value, or 0. Reads it only once, as the
// next restart leads to the firmware.
uint32_t readProgramNote();

// For a program: restarts the chip, and the firmware shows the home screen again
[[noreturn]] void returnToFirmware();

#endif
