#ifndef _GAME_TIGER_OVERLAY_H
#define _GAME_TIGER_OVERLAY_H

// Code that has to run from RAM, as the flash is slow, but only while one kind of game
// runs. In a program that has more than one kind, all of these share the same memory:
// its linker/section_extra_post_data.incl has a list of them. Nothing else may call
// this code.

#if defined(__arm__) && defined(GAMETIGER_APP)

// A program in the slot has the RAM to itself, and only one kind of game. Its code goes
// to the RAM at the start, like other code that is time critical.
#include <stdint.h>
#include <string.h>

#define OVERLAY_CODE(name) __attribute__((noinline, section(".time_critical.overlay_" name)))
#define OVERLAY_DATA(name) __attribute__((section(".data.overlay_" name)))
#define LOAD_OVERLAY(name) do {} while(0)

#elif defined(__arm__)

#include <stdint.h>
#include <string.h>

#define OVERLAY_CODE(name) __attribute__((noinline, section(".overlay_code_" name)))
#define OVERLAY_DATA(name) __attribute__((section(".overlay_data_" name)))

// Copies the code of one kind of game to the RAM. Call it before using any of it.
#define LOAD_OVERLAY(name) \
    do { \
        extern uint32_t __overlay_##name##_start[], __overlay_##name##_end[], __overlay_##name##_source[]; \
        memcpy(__overlay_##name##_start, __overlay_##name##_source, (uintptr_t)__overlay_##name##_end - (uintptr_t)__overlay_##name##_start); \
        __asm volatile("dsb; isb"); \
    } while(0)

#else

#define OVERLAY_CODE(name)
#define OVERLAY_DATA(name)
#define LOAD_OVERLAY(name)

#endif

#endif
