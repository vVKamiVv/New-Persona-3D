/* At 60 Hz (Zakuro's ZAKURO_DOUBLE_VBLANK) the game updates once a refresh instead of every other one.
   The overrides in this folder keep their values moving at the 30 Hz speed then, and do what the game
   does when it is off. */
#include <stdlib.h>
#include "pace.h"

int pace_sixty(void) {
    static int on = -1;
    if (on < 0) {
        const char *value = getenv("ZAKURO_DOUBLE_VBLANK");
        on = value && *value && strcmp(value, "0") != 0;
    }
    return on;
}
