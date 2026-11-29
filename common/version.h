#pragma once

// One version for the DLL and the setup utility: the utility installs the DLL it carries, and
// compares this against the installed DLL's version resource.
#define KEY2ISAAC_VERSION "0.1.0"
#define KEY2ISAAC_VERSION_W L"0.1.0"
#define KEY2ISAAC_VERSION_NUM 0, 1, 0, 0

// Extra keyboards the DLL adds to the game. Isaac has 4 player slots; keyboard 1 is the game's own.
#define KEY2ISAAC_MAX_KEYBOARDS 3
