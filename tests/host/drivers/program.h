#pragma once

#include <stdint.h>

// The tests only notice that a program would start, or go back to the firmware
inline int programStarts, programVolume, programReturns;
inline uint32_t programValue, programNote;
inline void startProgram(int volume, uint32_t value) {
    programStarts++;
    programVolume = volume;
    programValue = value;
}
inline bool handleProgramNote() { return false; }
inline uint32_t readProgramNote() { return programNote; }
inline void returnToFirmware() { programReturns++; }
