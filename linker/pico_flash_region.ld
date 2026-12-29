/* The slot for games, see src/engine/applink.h. Without its last block, which says
   what is in the slot. A program uses it with pico_add_linker_script_override_path. */
FLASH(rx) : ORIGIN = 0x10200000, LENGTH = 4864K - 64K
