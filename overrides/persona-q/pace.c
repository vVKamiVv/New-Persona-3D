/* With Zakuro's 60 FPS enhancement on, the game updates once a refresh instead of every other one. The overrides in this
   folder keep its values moving at the 30 Hz speed then, and do what the game does when it is off. */
#include "pace.h"

int pace_on;

/* the game updates at 30 Hz for now though 60 is asked for (frame.c) */
static int held;

int pace_sixty(void) { return pace_on && !held; }

void pace_hold(int on) { held = on; }
