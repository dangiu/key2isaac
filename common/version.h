#pragma once

// One version for the DLL and the setup utility, released together in one zip. The utility
// compares the version resource of the DLL next to it with the one installed in the game.
#define KEY2ISAAC_VERSION "0.2.0"
#define KEY2ISAAC_VERSION_W L"0.2.0"
#define KEY2ISAAC_VERSION_NUM 0, 2, 0, 0

// Extra keyboards the DLL adds to the game. Isaac has 4 player slots; keyboard 1 is the game's own.
#define KEY2ISAAC_MAX_KEYBOARDS 3
