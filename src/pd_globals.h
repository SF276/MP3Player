#ifndef PD_GLOBALS_H
#define PD_GLOBALS_H

#include "pd_api.h"

// Global API pointer — set once in eventHandler(kEventInit), read everywhere.
extern PlaydateAPI* pd;

void pd_globals_init(PlaydateAPI* playdate);

#endif /* PD_GLOBALS_H */
