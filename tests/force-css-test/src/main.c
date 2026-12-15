#include "melee_gecko.h"

#define FORCE_MAGIC 0x46435354u /* 'FCST' */

typedef struct {
    uint32_t magic;
    uint8_t done;
} ForceState;

GECKO_DEFINE_STATE(ForceState, force_state)

void force_css_tick(void) {
    ForceState *state = force_state();
    if (state->magic != FORCE_MAGIC) {
        gecko_memset(state, 0, sizeof(*state));
        state->magic = FORCE_MAGIC;
    }
    if (state->done) {
        return;
    }

    uint32_t scene = *(volatile uint32_t *)0x80479D30u;
    if ((scene >> 24) == 1u) {
        state->done = 1;
        gm_ChangeGameModeAfterCurrentScene(2); /* GM_VS */
        gm_801A4B60();
    }
}
