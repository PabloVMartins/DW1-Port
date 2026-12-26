/* Widescreen: kinds of game objects (addObject ids) that belong to the world and may be drawn in the
   margins. The other 2D drawing stays inside the original 320 pixels, because the game parks
   interface pieces just outside the screen. */
int dw_is_world_object(int id)
{
    switch (id) {
    case 0x179: /* aura projectile */
    case 0x192: /* numbers and words over a character */
    case 0x194: /* thrown item */
    case 0x196: /* flee sign */
    case 0x1A6: /* "BATTLE" at the start of a fight */
    case 0x1B1: /* Monochromon's mood sign */
    case 0x500: /* attack effects */
    case 0x51F: /* finishers of the port */
    case 0x501: /* stat items */
    case 0x502: /* particles around a character */
    case 0x600: case 0x601: case 0x602: /* particles, clouds, flashes */
    case 0x604: case 0x605: case 0x608: case 0x80A: case 0x80B: case 0x80C: /* evolution and rebirth scenes */
    case 0x607: case 0x609: case 0x60B: case 0x60C: case 0x60D: /* pieces of those scenes and Machinedramon's */
    case 0x805: case 0x806: case 0x808: /* poison, confusion */
    case 0x80D: case 0x80E: case 0x80F: case 0x810: /* finisher aura, butterfly, stun */
    case 0x814: case 0x815: case 0x816: case 0x817: case 0x818: /* stat and healing effects */
    case 0xFA7: case 0xFA8: /* food in the hand, poop */
        return 1;
    default:
        return 0;
    }
}

/* In the arena (tournament and versus: GAME_STATE 4 and 5) nothing updates isOnScreen by position:
   the game turns it off to hide someone (the tamer, the partner on the bracket screen). */
int dw_hidden_on_purpose(void)
{
    extern signed char GAME_STATE;
    return GAME_STATE == 4 || GAME_STATE == 5;
}
