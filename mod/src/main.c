/*
 * warmup-css: play your selected character on a flat-shaded Battlefield
 * collision overlay while locked in and searching on the online CSS.
 *
 * Controls:
 *   Searching on the online CSS              opens warm-up automatically
 *   START (while warming up)                 leave warm-up
 *   START (while searching, closed)          re-enter warm-up
 *   Connecting to an opponent                leaves warm-up automatically
 *
 * The stage uses a synthetic Battlefield-shaped MapCollData placed at x=5000
 * (far from the menu room) and drawn in the render tail with flat-shaded GX
 * quads: no textures, no background model, no music, no stage hazards.
 */

#include "melee_gecko.h"

#define WARMUP_MAGIC 0x574D5550u /* 'WMUP' */
#define WARMUP_SCENE_ONLINE_CSS 0x0008u
#define WARMUP_STAGE_GRKIND 0x24 /* Gr_Kind_Battle */
#define WARMUP_CSSDT_ADDR 0x80005614u
#define WARMUP_SCENE_WORD_ADDR 0x80479D30u
#define WARMUP_R13_ONLINE_MODE (-0x5060)

#define WARMUP_LBHEAP_ADDR 0x80431FA0u
#define WARMUP_LBMEM_MGR_SIZE_ADDR 0x80431F80u
#define WARMUP_PRELOAD_ENTRIES_ADDR 0x80432124u
#define WARMUP_PRELOAD_PERSISTENT_HEAP_ADDR 0x804329E4u
#define WARMUP_PRELOAD_ENTRY_COUNT 80u
#define WARMUP_PRELOAD_ENTRY_STRIDE 0x1Cu
/* Two OS heaps are carved from the top of AllM (shrinking h->hi) so AllM
 * compaction never moves our allocations: main_heap holds persistent systems
 * and HSD_ObjAlloc pools, while char_heap holds lbHeap[0] loadArchive()
 * fallbacks and is destroyed/recreated cleanly on character switches. */
#define WARMUP_MAIN_HEAP_SIZE 0x160000u
#define WARMUP_CHAR_HEAP_SIZE 0x1A0000u
#define WARMUP_DATA_HEAP_SIZE (WARMUP_MAIN_HEAP_SIZE + WARMUP_CHAR_HEAP_SIZE)

#define WARMUP_PTCL_HEADS_ADDR 0x804D0908u
#define WARMUP_PTCL_BANK_BASE_ADDR 0x804D0948u
#define WARMUP_PTCL_BANK_ARRAYS 6u
#define WARMUP_PTCL_BANK_STRIDE 0x104u
#define WARMUP_PTCL_ALLOC_ADDR 0x804D0F60u
#define WARMUP_PTCL_ACTIVE_COUNT_ADDR 0x804D78E2u
#define WARMUP_GEN_HEAD_ADDR 0x804D78FCu
#define WARMUP_EFLIB_PARAM_TABLE_ADDR 0x80458F60u

#define WARMUP_SI_GRKIND 0x88u
#define WARMUP_STAGE_INFO_SIZE 0x748u
#define WARMUP_MPCOLL_FRAME_ADDR 0x804D64ACu
#define WARMUP_FIGHTER_ALLOC_ADDR 0x80458FD0u
#define WARMUP_GOBJ_ALLOC_ADDR 0x804CE38Cu
#define WARMUP_SFX_START 0x117 /* mainbb: Bunny Hood pickup */
#define WARMUP_SFX_END 0x118   /* mainbc: Bunny Hood dash */

#define WARMUP_INPUT_DELAY_MAX 15u
#define WARMUP_SLIPPI_CMD_GET_DELAY 0xD5u
#define WARMUP_EXI_READ 0u
#define WARMUP_EXI_WRITE 1u
#define FN_EXITransferBuffer ((void (*)(void *, uint32_t, uint32_t))0x800055F0u)

typedef struct {
    uint32_t flags;
    uint32_t freehead;
    uint32_t used;
    uint32_t free;
    uint32_t peak;
} WarmUpObjAllocData;

/* Raw PADStatus layout (dolphin/pad.h), kept local so the Gecko build does not
 * need to pull in the Dolphin headers.  The queue entries are 12 bytes each. */
typedef struct {
    uint16_t button;
    int8_t stick_x;
    int8_t stick_y;
    int8_t substick_x;
    int8_t substick_y;
    uint8_t trigger_left;
    uint8_t trigger_right;
    uint8_t analog_a;
    uint8_t analog_b;
    int8_t err;
    uint8_t pad;
} WarmUpRawPad;

typedef struct {
    WarmUpRawPad stat[4];
} WarmUpRawPadData;

typedef char WarmUpRawPadSizeCheck[(sizeof(WarmUpRawPad) == 12) ? 1 : -1];
typedef char WarmUpRawPadDataSizeCheck[
    (sizeof(WarmUpRawPadData) == 48) ? 1 : -1];

typedef struct {
    uint8_t qnum;
    uint8_t qread;
    uint8_t qwrite;
    uint8_t qcount;
    uint8_t qtype;
    uint8_t pad[3];
    WarmUpRawPadData *queue;
} WarmUpPadLib;

#define WARMUP_PAD_LIB_ADDR 0x804C1F78u
#define WARMUP_PAD_QUEUE_SLOTS 5u

#define GX_VA_POS 9
#define GX_DIRECT 1
#define GX_POS_XYZ 1
#define GX_F32 4
#define GX_DISABLE 0
#define GX_ENABLE 1
#define GX_EQUAL 2
#define GX_LEQUAL 3
#define GX_CULL_NONE 0
#define GX_BM_BLEND 1
#define GX_BL_SRCALPHA 4
#define GX_BL_INVSRCALPHA 5
#define GX_LO_NOOP 5

typedef struct WarmUpAllocEntry {
    struct WarmUpAllocEntry *next;
    void *addr;
    uint32_t size;
} WarmUpAllocEntry;

typedef struct WarmUpMemHandle {
    struct WarmUpMemHandle *next;
    void *lo;
    void *hi;
    WarmUpAllocEntry *blocks;
} WarmUpMemHandle;

typedef struct {
    float x;
    float y;
} WarmUpVec2;

typedef struct {
    uint16_t v0_idx;
    uint16_t v1_idx;
    int16_t prev_id0;
    int16_t next_id0;
    int16_t prev_id1;
    int16_t next_id1;
    uint16_t hi_flags;
    uint16_t lo_flags;
} WarmUpMapLine;

typedef struct {
    int16_t start;
    int16_t count;
} WarmUpMapRange;

typedef struct {
    WarmUpMapRange ranges[5];
    float left_bound;
    float bottom_bound;
    float right_bound;
    float top_bound;
    int16_t vtx_start;
    int16_t vtx_count;
} WarmUpMapJoint;

typedef struct {
    WarmUpVec2 *verts;
    int vert_count;
    WarmUpMapLine *lines;
    int line_count;
    WarmUpMapRange ranges[5];
    WarmUpMapJoint *joints;
    int joint_count;
    int x2C;
} WarmUpMapColl;

typedef struct {
    uint32_t magic;
    uint8_t active;
    uint8_t pending_activate;
    uint8_t pending_deactivate;
    uint8_t suppress_inputs;
    uint8_t prev_start;
    uint8_t auto_opened;
    uint8_t stage_ready;
    uint8_t camera_ready;
    uint8_t systems_ready;
    uint8_t lights_ready;
    uint8_t has_loaded_char;
    uint8_t wait_first_land;
    uint8_t first_land_timer;
    uint8_t helper_text_shown;
    uint8_t local_port;
    uint8_t cam_has_up;
    uint8_t input_delay_frames;
    uint8_t input_delay_index;
    uint8_t input_delay_port;
    uint8_t input_delay_primed;
    uint8_t input_delay_configured;
    uint8_t input_delay_raw_index;
    uint8_t input_delay_raw_port;
    uint8_t input_delay_raw_primed;
    uint8_t reserved_gobj_held[2];
    uint8_t reserved_fp_held[2];
    int32_t main_heap;
    int32_t char_heap;
    uint32_t heap_start;
    uint32_t char_heap_start;
    uint32_t heap_end;
    uint32_t allm_handle;
    uint32_t reserved_gobj[2];
    uint32_t reserved_fp[2];
    uint32_t helper_text_struct;
    int32_t helper_subtext_idx;
    uint8_t character;
    uint8_t costume;
    uint8_t ssm_loaded_char;
    uint16_t respawn_timer;
    uint32_t css_cam_gobj;
    Vec3 cam_eye;
    Vec3 cam_interest;
    Vec3 cam_up;
    float cam_fov;
    float cam_near;
    float cam_far;
    float cam_aspect;
    WarmUpVec2 stage_verts[26];
    WarmUpMapLine stage_lines[23];
    WarmUpMapJoint stage_joint;
    WarmUpMapColl stage_coll;
    HSD_PadStatus input_delay_buf[WARMUP_INPUT_DELAY_MAX];
    WarmUpRawPad input_delay_raw_buf[WARMUP_INPUT_DELAY_MAX];
} WarmUpState;

typedef struct {
    int8_t ckind;
    uint8_t slot_type;
    int8_t stocks;
    uint8_t color;
    uint8_t slot;
    int8_t spawn_pos;
    int8_t spawn_dir;
    uint8_t sub_color;
    int8_t handicap;
    uint8_t team;
    uint8_t nametag;
    uint8_t xB;
    uint8_t xC;
    uint8_t xD;
    uint8_t cpu_kind;
    uint8_t cpu_level;
    uint16_t damage;
    uint16_t damage1;
    uint16_t hp;
    uint8_t pad[2];
    float attack_ratio;
    float defense_ratio;
    float model_scale;
} WarmUpPlayerInit;

typedef struct {
    uint8_t pad[0x70];
    WarmUpPlayerInit players[6];
} WarmUpCSSData;

/* One canonical inline-.text state, owned by the pad hook. */
GECKO_DEFINE_STATE(WarmUpState, warmup_state_owner)

static inline bool warmup_valid_ptr(uint32_t addr) {
    return addr >= 0x80000000u && addr < 0x84000000u && (addr & 3u) == 0u;
}

static inline uint8_t *warmup_r13(void) {
    uint8_t *r13;
    __asm__("mr %0, 13" : "=r"(r13));
    return r13;
}

static inline uint8_t *warmup_r2(void) {
    uint8_t *r2;
    __asm__("mr %0, 2" : "=r"(r2));
    return r2;
}

static inline uint8_t *warmup_lbheap_state(void) {
    uint32_t insn = *(volatile uint32_t *)(uintptr_t)0x80015C00u;
    if ((insn & 0xFFFF0000u) == 0x80020000u) {
        uint32_t ptr =
            *(volatile uint32_t *)(uintptr_t)(warmup_r2() + (insn & 0xFFFFu));
        if (warmup_valid_ptr(ptr)) {
            return (uint8_t *)(uintptr_t)ptr;
        }
    }
    return (uint8_t *)(uintptr_t)WARMUP_LBHEAP_ADDR;
}

static inline uint16_t warmup_scene_mm(void) {
    uint32_t w = *(volatile uint32_t *)(uintptr_t)WARMUP_SCENE_WORD_ADDR;
    return (uint16_t)(((w << 8) | (w >> 24)) & 0xFFFFu);
}

static inline uint32_t warmup_current_css_cam(void) {
    return *(volatile uint32_t *)mnCharSel_804D6CB8;
}

static inline uint32_t warmup_cssdt(void) {
    uint32_t cssdt = *(volatile uint32_t *)(uintptr_t)WARMUP_CSSDT_ADDR;
    if (!warmup_valid_ptr(cssdt)) {
        return 0;
    }
    return cssdt;
}

static inline uint32_t warmup_msrb(void) {
    uint32_t cssdt = warmup_cssdt();
    if (cssdt == 0) {
        return 0;
    }
    uint32_t msrb = *(volatile uint32_t *)(uintptr_t)cssdt;
    if (!warmup_valid_ptr(msrb)) {
        return 0;
    }
    return msrb;
}

static inline bool warmup_is_css(void) {
    return warmup_scene_mm() == WARMUP_SCENE_ONLINE_CSS;
}

static inline bool warmup_is_online_css(void) {
    if (!warmup_is_css()) {
        return false;
    }
    uint8_t mode = warmup_r13()[WARMUP_R13_ONLINE_MODE];
    /* 0 Ranked, 1 Unranked, 2 Direct, 3 Teams, 4 Party. */
    return mode <= 4u;
}

static inline bool warmup_is_searching(void) {
    if (!warmup_is_online_css()) {
        return false;
    }
    if (*mnCharSel_804D6CF6 != 0 || *mnCharSel_804D6CF7 == 0) {
        return false;
    }
    uint32_t msrb = warmup_msrb();
    if (msrb == 0) {
        return false;
    }
    uint8_t connection = *(volatile uint8_t *)(uintptr_t)msrb;
    uint8_t ready = *(volatile uint8_t *)(uintptr_t)(msrb + 1u);
    return ready != 0 && (connection == 1u || connection == 2u);
}

static inline bool warmup_connection_finished(void) {
    uint32_t msrb = warmup_msrb();
    if (msrb == 0) {
        return true;
    }
    uint8_t connection = *(volatile uint8_t *)(uintptr_t)msrb;
    uint8_t ready = *(volatile uint8_t *)(uintptr_t)(msrb + 1u);
    return ready == 0 || (connection != 1u && connection != 2u);
}

static void warmup_clear_pad(HSD_PadStatus *pad) {
    /* Zero the whole polled snapshot.  err == 0 still means "connected". */
    gecko_memset(pad, 0, sizeof(*pad));
}

static uint8_t warmup_query_input_delay(void) {
    /* EXITransferBuffer flushes/invalidates 32-byte cache blocks. */
    uint8_t raw[64];
    uint8_t *buf =
        (uint8_t *)(((uintptr_t)raw + 31u) & ~(uintptr_t)31u);
    gecko_memset(raw, 0, sizeof(raw));
    buf[0] = WARMUP_SLIPPI_CMD_GET_DELAY;
    FN_EXITransferBuffer(buf, 1u, WARMUP_EXI_WRITE);
    FN_EXITransferBuffer(buf, 2u, WARMUP_EXI_READ);
    uint8_t delay = buf[1];
    if (delay > WARMUP_INPUT_DELAY_MAX) {
        delay = WARMUP_INPUT_DELAY_MAX;
    }
    return delay;
}

static void warmup_reset_input_delay(WarmUpState *state) {
    state->input_delay_index = 0u;
    state->input_delay_port = 0xFFu;
    state->input_delay_primed = 0u;
    state->input_delay_raw_index = 0u;
    state->input_delay_raw_port = 0xFFu;
    state->input_delay_raw_primed = 0u;
    gecko_memset(state->input_delay_buf, 0, sizeof(state->input_delay_buf));
    gecko_memset(state->input_delay_raw_buf, 0,
                 sizeof(state->input_delay_raw_buf));
}

/* Delays only HSD_PadGameStatus for the local warm-up fighter.  The window
 * layer keeps using live HSD_PadCopyStatus / HSD_PadMasterStatus, so CSS
 * navigation and the START toggle are unaffected. */
static void warmup_apply_input_delay(WarmUpState *state, uint8_t port) {
    uint8_t frames = state->input_delay_frames;
    if (frames == 0u || frames > WARMUP_INPUT_DELAY_MAX) {
        return;
    }

    HSD_PadStatus *status = &HSD_PadGameStatus[port];
    if (!state->input_delay_primed || state->input_delay_port != port) {
        HSD_PadStatus neutral;
        gecko_memset(&neutral, 0, sizeof(neutral));
        neutral.err = status->err;
        for (uint8_t i = 0u; i < frames; i++) {
            gecko_memcpy(&state->input_delay_buf[i], &neutral, sizeof(neutral));
        }
        state->input_delay_index = 0u;
        state->input_delay_port = port;
        state->input_delay_primed = 1u;
    }

    HSD_PadStatus live;
    HSD_PadStatus delayed;
    gecko_memcpy(&live, status, sizeof(live));
    gecko_memcpy(&delayed, &state->input_delay_buf[state->input_delay_index],
                 sizeof(delayed));
    gecko_memcpy(&state->input_delay_buf[state->input_delay_index], &live,
                 sizeof(live));

    uint8_t next = state->input_delay_index + 1u;
    if (next >= frames) {
        next = 0u;
    }
    state->input_delay_index = next;
    gecko_memcpy(status, &delayed, sizeof(delayed));
}

/* UCF's pad-buffer hook reads the raw PADStatus slot that
 * HSD_PadRenewMasterStatus just consumed.  Replace that slot with the same
 * delayed raw stream so UCF's cardinal snap, input history and dashback hook
 * see the delayed inputs instead of the live ones.  Master/Copy remain live,
 * so CSS navigation and the START toggle are unaffected. */
static void warmup_apply_raw_input_delay(WarmUpState *state, uint8_t port) {
    uint8_t frames = state->input_delay_frames;
    if (frames == 0u || frames > WARMUP_INPUT_DELAY_MAX || port >= 4u) {
        return;
    }

    volatile WarmUpPadLib *lib = (volatile WarmUpPadLib *)WARMUP_PAD_LIB_ADDR;
    WarmUpRawPadData *queue = lib->queue;
    if (queue == (WarmUpRawPadData *)0) {
        return;
    }

    uint8_t qread = lib->qread;
    uint8_t slot = (qread == 0u) ? (WARMUP_PAD_QUEUE_SLOTS - 1u)
                                 : (uint8_t)(qread - 1u);
    if (slot >= WARMUP_PAD_QUEUE_SLOTS) {
        return;
    }

    WarmUpRawPad *raw = &queue[slot].stat[port];
    if (!state->input_delay_raw_primed ||
        state->input_delay_raw_port != port) {
        WarmUpRawPad neutral;
        gecko_memset(&neutral, 0, sizeof(neutral));
        neutral.err = raw->err;
        for (uint8_t i = 0u; i < frames; i++) {
            gecko_memcpy(&state->input_delay_raw_buf[i], &neutral,
                         sizeof(neutral));
        }
        state->input_delay_raw_index = 0u;
        state->input_delay_raw_port = port;
        state->input_delay_raw_primed = 1u;
    }

    WarmUpRawPad live;
    WarmUpRawPad delayed;
    gecko_memcpy(&live, raw, sizeof(live));
    gecko_memcpy(&delayed,
                 &state->input_delay_raw_buf[state->input_delay_raw_index],
                 sizeof(delayed));
    gecko_memcpy(&state->input_delay_raw_buf[state->input_delay_raw_index],
                 &live, sizeof(live));

    uint8_t next = state->input_delay_raw_index + 1u;
    if (next >= frames) {
        next = 0u;
    }
    state->input_delay_raw_index = next;
    gecko_memcpy(raw, &delayed, sizeof(delayed));
}

typedef struct {
    int32_t saved_hsd_heap;
    int32_t saved_lb_id;
    volatile int32_t *lb_id_slot;
} WarmUpHeapScope;

static void warmup_heap_enter(WarmUpState *state, WarmUpHeapScope *scope) {
    scope->saved_hsd_heap = HSD_GetHeap();
    scope->lb_id_slot = (volatile int32_t *)(warmup_lbheap_state() + 0x10u);
    scope->saved_lb_id = *scope->lb_id_slot;
    if (state->main_heap > 0) {
        *scope->lb_id_slot = state->main_heap;
        HSD_SetHeap(state->main_heap);
    }
}

static void warmup_char_heap_enter(WarmUpState *state, WarmUpHeapScope *scope) {
    scope->saved_hsd_heap = HSD_GetHeap();
    scope->lb_id_slot = (volatile int32_t *)(warmup_lbheap_state() + 0x10u);
    scope->saved_lb_id = *scope->lb_id_slot;
    if (state->main_heap > 0) {
        *scope->lb_id_slot =
            (state->char_heap > 0) ? state->char_heap : state->main_heap;
        HSD_SetHeap(state->main_heap);
    }
}

static void warmup_heap_leave(const WarmUpHeapScope *scope) {
    *scope->lb_id_slot = scope->saved_lb_id;
    HSD_SetHeap(scope->saved_hsd_heap);
}

static uint32_t warmup_mem_handle_max_end(const WarmUpMemHandle *h) {
    uint32_t max_end = (uint32_t)(uintptr_t)h->lo;
    WarmUpAllocEntry *b = h->blocks;
    while (warmup_valid_ptr((uint32_t)(uintptr_t)b)) {
        uint32_t end = (uint32_t)(uintptr_t)b->addr + b->size;
        if (end > max_end) {
            max_end = end;
        }
        b = b->next;
    }
    return max_end;
}

/* Reserves WARMUP_DATA_HEAP_SIZE from the top of AllM (heap 4) by shrinking
 * h->hi so AllM compaction never moves our private OS heaps. */
static int32_t warmup_create_data_heap(WarmUpState *state) {
    if (state->main_heap > 0) {
        return state->main_heap;
    }
    uint8_t *allm = warmup_lbheap_state() + 0x10u + 4u * 0x1Cu;
    if (*(volatile int32_t *)(allm + 0x18u) != 0) {
        return -1;
    }
    uint32_t handle_addr = *(volatile uint32_t *)(allm + 0x04u);
    if (!warmup_valid_ptr(handle_addr)) {
        return -1;
    }
    WarmUpMemHandle *h = (WarmUpMemHandle *)(uintptr_t)handle_addr;
    if (!warmup_valid_ptr((uint32_t)(uintptr_t)h->lo) ||
        !warmup_valid_ptr((uint32_t)(uintptr_t)h->hi)) {
        return -1;
    }
    uint32_t max_end = warmup_mem_handle_max_end(h);
    uint32_t old_hi = (uint32_t)(uintptr_t)h->hi;
    uint32_t new_hi = (old_hi - WARMUP_DATA_HEAP_SIZE) & ~31u;
    if (new_hi < max_end && new_hi < old_hi) {
        lbDvd_80017598(4);
        lbDvd_8001823C();
        max_end = warmup_mem_handle_max_end(h);
    }
    if (new_hi < max_end || new_hi >= old_hi) {
        return -1;
    }
    uint32_t char_start = (new_hi + WARMUP_MAIN_HEAP_SIZE) & ~31u;
    if (char_start <= new_hi || char_start >= old_hi) {
        return -1;
    }
    h->hi = (void *)(uintptr_t)new_hi;
    int32_t main_heap =
        OSCreateHeap((void *)(uintptr_t)new_hi, (void *)(uintptr_t)char_start);
    if (main_heap < 0) {
        h->hi = (void *)(uintptr_t)old_hi;
        return -1;
    }
    int32_t char_heap =
        OSCreateHeap((void *)(uintptr_t)char_start, (void *)(uintptr_t)old_hi);
    if (char_heap < 0) {
        OSDestroyHeap(main_heap);
        h->hi = (void *)(uintptr_t)old_hi;
        return -1;
    }
    state->main_heap = main_heap;
    state->char_heap = char_heap;
    state->heap_start = new_hi;
    state->char_heap_start = char_start;
    state->heap_end = old_hi;
    state->allm_handle = handle_addr;
    return main_heap;
}

static void warmup_reset_char_heap(WarmUpState *state) {
    if (state->char_heap > 0) {
        OSDestroyHeap(state->char_heap);
        state->char_heap = 0;
    }
    if (state->char_heap_start != 0u && state->heap_end > state->char_heap_start) {
        state->char_heap = OSCreateHeap((void *)(uintptr_t)state->char_heap_start,
                                        (void *)(uintptr_t)state->heap_end);
    }
}

static void warmup_destroy_data_heap(WarmUpState *state) {
    if (state->char_heap > 0) {
        OSDestroyHeap(state->char_heap);
        state->char_heap = 0;
    }
    state->char_heap_start = 0;
    if (state->main_heap > 0) {
        OSDestroyHeap(state->main_heap);
        state->main_heap = 0;
    }
    if (state->heap_end != 0) {
        uint8_t *allm = warmup_lbheap_state() + 0x10u + 4u * 0x1Cu;
        int32_t status = *(volatile int32_t *)(allm + 0x18u);
        uint32_t handle = *(volatile uint32_t *)(allm + 0x04u);
        if (status == 0 && handle == state->allm_handle &&
            warmup_valid_ptr(handle)) {
            WarmUpMemHandle *h = (WarmUpMemHandle *)(uintptr_t)handle;
            if ((uint32_t)(uintptr_t)h->hi == state->heap_start) {
                h->hi = (void *)(uintptr_t)state->heap_end;
            }
        }
        state->heap_start = 0;
        state->heap_end = 0;
        state->allm_handle = 0;
    }
}

static void warmup_deactivate(WarmUpState *state);

static void warmup_abandon_if_needed(WarmUpState *state) {
    if (state->magic != WARMUP_MAGIC) {
        return;
    }
    if (state->stage_ready == 0 && state->camera_ready == 0 &&
        state->active == 0 && state->main_heap <= 0 &&
        state->heap_end == 0 && state->helper_text_struct == 0u) {
        return;
    }
    if (!warmup_is_css()) {
        /* True scene exit: Melee runs lbHeap_80015900() / HSD_CreateMainHeap(),
         * so destroy our AllM carve-out and reset all inline state. */
        warmup_destroy_data_heap(state);
        gecko_memset(state, 0, sizeof(*state));
        state->magic = WARMUP_MAGIC;
        state->prev_start = 1u;
        state->ssm_loaded_char = 0xFFu;
        state->helper_subtext_idx = -1;
        return;
    }
    if (*mnCharSel_804D6CF6 != 0 ||
        (state->camera_ready &&
         state->css_cam_gobj != warmup_current_css_cam())) {
        /* Sub-overlay inside CSS (e.g. NameEntry / Rules): keep main_heap,
         * systems_ready, and stage_ready alive so HSD class/ObjAlloc pools
         * never dangle, and release CSS camera, lights, and helper text state. */
        if (state->active) {
            warmup_deactivate(state);
        }
        state->camera_ready = 0;
        state->css_cam_gobj = 0;
        state->lights_ready = 0;
        state->helper_text_struct = 0u;
        state->helper_subtext_idx = -1;
        state->helper_text_shown = 0u;
        state->prev_start = 1u;
    }
}

static bool warmup_read_selection(WarmUpState *state) {
    uint32_t css = *(volatile uint32_t *)mnCharSel_804D6CB0;
    if (!warmup_valid_ptr(css)) {
        return false;
    }
    uint8_t port = *mnCharSel_804D6CF0;
    if (port >= 4u) {
        port = 0;
    }
    WarmUpCSSData *data = (WarmUpCSSData *)(uintptr_t)css;
    int8_t ckind = data->players[port].ckind;
    if (ckind < 0 || ckind > 25) {
        return false;
    }
    state->local_port = port;
    state->character = (uint8_t)ckind;
    state->costume = data->players[port].color;
    return true;
}

static void warmup_destroy_items(void) {
    uint32_t heads_ptr = *(volatile uint32_t *)(uintptr_t)0x804D782Cu;
    if (!warmup_valid_ptr(heads_ptr)) {
        return;
    }
    HSD_GObj *g = ((HSD_GObj **)(uintptr_t)heads_ptr)[9];
    while (warmup_valid_ptr((uint32_t)(uintptr_t)g)) {
        HSD_GObj *next = g->next;
        efLib_DestroyAll(g);
        Item_8026A8EC(g);
        g = next;
    }
}

static void warmup_destroy_effects(void) {
    uint32_t heads_ptr = *(volatile uint32_t *)(uintptr_t)0x804D782Cu;
    if (warmup_valid_ptr(heads_ptr)) {
        for (int link = 11; link <= 12; link++) {
            HSD_GObj *g = ((HSD_GObj **)(uintptr_t)heads_ptr)[link];
            while (warmup_valid_ptr((uint32_t)(uintptr_t)g)) {
                HSD_GObj *next = g->next;
                uint32_t eff_addr = (uint32_t)(uintptr_t)g->user_data;
                if (warmup_valid_ptr(eff_addr)) {
                    *(volatile uint8_t *)(uintptr_t)(eff_addr + 0x29u) = 0u;
                    efLib_Destroy(g);
                }
                g = next;
            }
        }
    }
    for (uint32_t i = 0; i < 8u; i++) {
        *(volatile uint32_t *)(uintptr_t)(WARMUP_EFLIB_PARAM_TABLE_ADDR +
                                          i * 8u) = 0u;
    }

    volatile uint32_t *ptcl_heads =
        (volatile uint32_t *)(uintptr_t)WARMUP_PTCL_HEADS_ADDR;
    volatile uint16_t *ptcl_active =
        (volatile uint16_t *)(uintptr_t)WARMUP_PTCL_ACTIVE_COUNT_ADDR;
    for (int link = 0; link < 16; link++) {
        for (int guard = 0; guard < 1024; guard++) {
            uint32_t pp_addr = ptcl_heads[link];
            if (!warmup_valid_ptr(pp_addr)) {
                break;
            }
            ptcl_heads[link] = *(volatile uint32_t *)(uintptr_t)pp_addr;

            uint32_t gen_addr = *(volatile uint32_t *)(uintptr_t)(pp_addr + 0x88u);
            if (warmup_valid_ptr(gen_addr)) {
                volatile uint32_t *num_child =
                    (volatile uint32_t *)(uintptr_t)(gen_addr + 0x50u);
                if (*num_child > 0u) {
                    *num_child -= 1u;
                }
            }
            uint32_t srt_addr = *(volatile uint32_t *)(uintptr_t)(pp_addr + 0x8Cu);
            if (warmup_valid_ptr(srt_addr)) {
                psRemoveParticleAppSRT((void *)(uintptr_t)pp_addr);
            }
            psClearPointJObj((void *)(uintptr_t)pp_addr);
            HSD_ObjFree((void *)(uintptr_t)WARMUP_PTCL_ALLOC_ADDR,
                        (void *)(uintptr_t)pp_addr);
            if (*ptcl_active > 0u) {
                *ptcl_active -= 1u;
            }
        }
    }

    volatile uint32_t *gen_head =
        (volatile uint32_t *)(uintptr_t)WARMUP_GEN_HEAD_ADDR;
    for (int guard = 0; guard < 512; guard++) {
        uint32_t gen_addr = *gen_head;
        if (!warmup_valid_ptr(gen_addr)) {
            break;
        }
        hsd_8039D4DC((void *)(uintptr_t)gen_addr);
        if (*gen_head == gen_addr) {
            break;
        }
    }
}

static bool warmup_fighter_is_sleeping(const HSD_GObj *entity) {
    uint32_t fp_addr = (uint32_t)(uintptr_t)entity->user_data;
    if (!warmup_valid_ptr(fp_addr)) {
        return false;
    }
    return (*(volatile uint8_t *)(uintptr_t)(fp_addr + 0x221Fu) & 0x10u) != 0u;
}

static bool warmup_pos_oob(const Vec3 *pos) {
    GECKO_FLOATS(bounds, 4790.0, 5210.0, 180.0, -95.0);
    return pos->x < bounds[0] || pos->x > bounds[1] || pos->y > bounds[2] ||
           pos->y < bounds[3];
}

static void warmup_reset_spawn_pos(void) {
    GECKO_FLOAT(one, 1.0);
    GECKO_FLOATS(pos_xyz, 5000.0, 0.0, 0.0);
    Vec3 pos;
    pos.x = pos_xyz[0];
    pos.y = pos_xyz[1];
    pos.z = pos_xyz[2];
    Player_80032768(0, &pos);
    Player_SetFacingDirection(0, one);
}

static void warmup_teleport_entity(HSD_GObj *entity) {
    warmup_reset_spawn_pos();

    ftCo_800D331C(entity);
    efLib_DestroyAll(entity);
    Fighter_Spawn(entity);

    uint32_t fp_addr = (uint32_t)(uintptr_t)entity->user_data;
    if (warmup_valid_ptr(fp_addr)) {
        gecko_memset((void *)(uintptr_t)(fp_addr + 0x74u), 0, 0x3Cu);
        gecko_memset((void *)(uintptr_t)(fp_addr + 0xE4u), 0, 0x14u);
    }
    ftCommon_8007D92C(entity);
}

static void warmup_objalloc_push(WarmUpObjAllocData *alloc, uint32_t addr) {
    *(volatile uint32_t *)(uintptr_t)addr = alloc->freehead;
    alloc->freehead = addr;
    alloc->free += 1u;
    if (alloc->used > 0u) {
        alloc->used -= 1u;
    }
}

static bool warmup_objalloc_unlink(WarmUpObjAllocData *alloc, uint32_t target) {
    volatile uint32_t *link = &alloc->freehead;
    for (int guard = 0; guard < 2048; guard++) {
        uint32_t cur = *link;
        if (!warmup_valid_ptr(cur)) {
            return false;
        }
        if (cur == target) {
            *link = *(volatile uint32_t *)(uintptr_t)cur;
            if (alloc->free > 0u) {
                alloc->free -= 1u;
            }
            alloc->used += 1u;
            return true;
        }
        link = (volatile uint32_t *)(uintptr_t)cur;
    }
    return false;
}

static void warmup_reserve_fighter_pairs(WarmUpState *state) {
    WarmUpObjAllocData *gobj_alloc =
        (WarmUpObjAllocData *)(uintptr_t)WARMUP_GOBJ_ALLOC_ADDR;
    WarmUpObjAllocData *fighter_alloc =
        (WarmUpObjAllocData *)(uintptr_t)WARMUP_FIGHTER_ALLOC_ADDR;

    uint32_t saved_head = gobj_alloc->freehead;
    uint32_t saved_free = gobj_alloc->free;
    gobj_alloc->freehead = 0u;
    gobj_alloc->free = 0u;

    for (int i = 0; i < 2; i++) {
        uint32_t g = (uint32_t)(uintptr_t)HSD_ObjAlloc(gobj_alloc);
        uint32_t fp = (uint32_t)(uintptr_t)HSD_ObjAlloc(fighter_alloc);
        state->reserved_gobj[i] = g;
        state->reserved_fp[i] = fp;
        state->reserved_gobj_held[i] = warmup_valid_ptr(g) ? 1u : 0u;
        state->reserved_fp_held[i] = warmup_valid_ptr(fp) ? 1u : 0u;
    }

    gobj_alloc->freehead = saved_head;
    gobj_alloc->free = saved_free;
}

static void warmup_restore_fighter_pairs(WarmUpState *state) {
    WarmUpObjAllocData *gobj_alloc =
        (WarmUpObjAllocData *)(uintptr_t)WARMUP_GOBJ_ALLOC_ADDR;
    WarmUpObjAllocData *fighter_alloc =
        (WarmUpObjAllocData *)(uintptr_t)WARMUP_FIGHTER_ALLOC_ADDR;
    int count = (state->character == 0x0Eu || state->character == 0x12u ||
                 state->character == 0x13u)
                    ? 2
                    : 1;
    for (int i = count - 1; i >= 0; i--) {
        if (state->reserved_gobj_held[i] &&
            warmup_valid_ptr(state->reserved_gobj[i])) {
            warmup_objalloc_push(gobj_alloc, state->reserved_gobj[i]);
            state->reserved_gobj_held[i] = 0u;
        }
        if (state->reserved_fp_held[i] &&
            warmup_valid_ptr(state->reserved_fp[i])) {
            warmup_objalloc_push(fighter_alloc, state->reserved_fp[i]);
            state->reserved_fp_held[i] = 0u;
        }
    }
}

static void warmup_destroy_fighter(WarmUpState *state) {
    WarmUpObjAllocData *gobj_alloc =
        (WarmUpObjAllocData *)(uintptr_t)WARMUP_GOBJ_ALLOC_ADDR;
    WarmUpObjAllocData *fighter_alloc =
        (WarmUpObjAllocData *)(uintptr_t)WARMUP_FIGHTER_ALLOC_ADDR;
    for (int i = 0; i < 2; i++) {
        HSD_GObj *entity = (HSD_GObj *)Player_GetEntityAtIndex(0, i);
        if (warmup_valid_ptr((uint32_t)(uintptr_t)entity)) {
            uint32_t g_addr = (uint32_t)(uintptr_t)entity;
            uint32_t fp_addr = (uint32_t)(uintptr_t)entity->user_data;
            if (!warmup_fighter_is_sleeping(entity)) {
                ftCo_800D331C(entity);
            }
            efLib_DestroyAll(entity);
            HSD_GObjFree(entity);
            for (int k = 0; k < 2; k++) {
                if (!state->reserved_gobj_held[k] &&
                    g_addr == state->reserved_gobj[k] &&
                    warmup_objalloc_unlink(gobj_alloc, g_addr)) {
                    state->reserved_gobj_held[k] = 1u;
                }
                if (!state->reserved_fp_held[k] &&
                    fp_addr == state->reserved_fp[k] &&
                    warmup_objalloc_unlink(fighter_alloc, fp_addr)) {
                    state->reserved_fp_held[k] = 1u;
                }
            }
        }
    }
    Player_InitOrResetPlayer(0);
    warmup_destroy_items();
    warmup_destroy_effects();
}

static void warmup_clear_ptcl_banks(void) {
    for (int i = 1; i < 51; i++) {
        if (i != 0x1F) {
            for (uint32_t arr = 0; arr < WARMUP_PTCL_BANK_ARRAYS; arr++) {
                *(volatile uint32_t *)(uintptr_t)(WARMUP_PTCL_BANK_BASE_ADDR +
                                                  arr * WARMUP_PTCL_BANK_STRIDE +
                                                  (uint32_t)i * 4u) = 0;
            }
        }
    }
}

static void warmup_reset_character_caches(WarmUpState *state) {
    ft_800852B0();
    ft_8008549C();
    for (int i = 1; i < 51; i++) {
        if (i != 0x1F) {
            *(volatile uint32_t *)(uintptr_t)(0x803C025Cu +
                                              (uint32_t)i * 0x0Cu + 0x08u) = 0;
        }
    }
    warmup_clear_ptcl_banks();
    warmup_reset_char_heap(state);
}

static bool warmup_allm_busy(void) {
    if (*(volatile uint32_t *)(uintptr_t)WARMUP_LBMEM_MGR_SIZE_ADDR != 0u ||
        *(volatile int32_t *)(uintptr_t)WARMUP_PRELOAD_PERSISTENT_HEAP_ADDR ==
            4) {
        return true;
    }
    for (uint32_t i = 0; i < WARMUP_PRELOAD_ENTRY_COUNT; i++) {
        uint32_t entry =
            WARMUP_PRELOAD_ENTRIES_ADDR + i * WARMUP_PRELOAD_ENTRY_STRIDE;
        int8_t entry_state = *(volatile int8_t *)(uintptr_t)(entry + 0x00u);
        int8_t heap = *(volatile int8_t *)(uintptr_t)(entry + 0x02u);
        if ((heap == 4 || heap == 5) &&
            (entry_state == 1 || entry_state == 2)) {
            return true;
        }
    }
    return false;
}

static void warmup_release_parsed_allm_entries(void) {
    for (uint32_t i = 0; i < WARMUP_PRELOAD_ENTRY_COUNT; i++) {
        uint32_t entry =
            WARMUP_PRELOAD_ENTRIES_ADDR + i * WARMUP_PRELOAD_ENTRY_STRIDE;
        int8_t entry_state = *(volatile int8_t *)(uintptr_t)(entry + 0x00u);
        int8_t heap = *(volatile int8_t *)(uintptr_t)(entry + 0x02u);
        int8_t load_state = *(volatile int8_t *)(uintptr_t)(entry + 0x03u);
        if (heap == 4 && (entry_state == 3 || entry_state == 4) &&
            load_state == 2) {
            *(volatile int16_t *)(uintptr_t)(entry + 0x08u) = -1;
        }
    }
    lbDvd_80017700(4);
    lbDvd_8001823C();
}

/* Moves non-fighter GObjs (such as CSS SisLib text on p_link 8) to p_link 7
 * so fighter list scans on HSD_GOBJ_PLINK_FIGHTER never dereference them. */
static void warmup_evacuate_fighter_plink(void) {
    uint32_t sis_ptr = *(volatile uint32_t *)(uintptr_t)0x804D797Cu;
    while (warmup_valid_ptr(sis_ptr)) {
        if (*(volatile uint8_t *)(uintptr_t)(sis_ptr + 0x0Cu) == 8u) {
            *(volatile uint8_t *)(uintptr_t)(sis_ptr + 0x0Cu) = 7u;
        }
        sis_ptr = *(volatile uint32_t *)(uintptr_t)sis_ptr;
    }

    uint32_t heads_ptr = *(volatile uint32_t *)(uintptr_t)0x804D782Cu;
    if (!warmup_valid_ptr(heads_ptr)) {
        return;
    }
    HSD_GObj *g = ((HSD_GObj **)(uintptr_t)heads_ptr)[8];
    while (warmup_valid_ptr((uint32_t)(uintptr_t)g)) {
        HSD_GObj *next = g->next;
        if (g->classifier != 4u) {
            HSD_GObjPLink_ChangeGObjPri_Unk(0, g, 7u, g->p_priority, NULL);
        }
        g = next;
    }
}

static bool warmup_spawn_fighter(WarmUpState *state, bool enable_input_now) {
    if (!warmup_read_selection(state)) {
        return false;
    }

    warmup_evacuate_fighter_plink();
    Player_InitAllPlayers();
    Player_SetSlottype(0, 0); /* Gm_PKind_Human */
    Player_SetPlayerCharacter(0, state->character);
    Player_SetCostumeId(0, state->costume);
    Player_SetStocks(0, 4);
    Player_SetTeam(0, 0);
    Player_SetPadPort(0, state->local_port);
    Player_SetHUDDamage(0, 0);
    Player_SetNametagSlotID(0, 0x78);
    Player_SetPlayerAndEntityCpuType(0, 0);
    Player_SetPlayerAndEntityCpuLevel(0, 0);

    GECKO_FLOAT(one, 1.0);
    Player_SetModelScale(0, one);
    Player_SetAttackRatio(0, one);
    Player_SetDefenseRatio(0, one);
    warmup_reset_spawn_pos();

    warmup_evacuate_fighter_plink();
    warmup_restore_fighter_pairs(state);
    Player_80031AD0(0);
    if (enable_input_now) {
        ftLib_EnableAllInput();
        state->wait_first_land = 0u;
        state->first_land_timer = 0u;
    } else {
        state->wait_first_land = 1u;
        state->first_land_timer = 90u;
    }
    return true;
}

static inline void warmup_set_line(WarmUpMapLine *l, uint16_t v0, uint16_t v1,
                                   int16_t p0, int16_t n0, uint16_t hi,
                                   uint16_t lo) {
    l->v0_idx = v0;
    l->v1_idx = v1;
    l->prev_id0 = p0;
    l->next_id0 = n0;
    l->hi_flags = hi;
    l->lo_flags = lo;
}

static bool warmup_load_stage(WarmUpState *state) {
    gecko_memset(stage_info, 0, WARMUP_STAGE_INFO_SIZE);
    Ground_801BFFB0();

    /* Exact Battlefield (GrNBa.dat * 0.8) collision placed at x=5000, far away
     * from the menu room.  The data must stay alive for as long as mpLib uses
     * it, so it is stored in the persistent state, not on the stack. */
    WarmUpVec2 *verts = state->stage_verts;
    WarmUpMapLine *lines = state->stage_lines;
    WarmUpMapJoint *joint = &state->stage_joint;
    WarmUpMapColl *coll = &state->stage_coll;

    GECKO_FLOATS(coords,
                 4981.2, 54.4,   5018.8, 54.4,
                 4964.4, -18.0,  4935.02, -6.0,
                 5064.98, -6.0,  5035.6, -18.0,
                 4931.6, 0.0,    5068.4, 0.0,
                 5060.0, 0.0,    5038.0, -21.2,
                 4962.0, -21.2,  4989.685, -31.257,
                 4989.6, -40.0,  5010.315, -31.257,
                 4967.2, -24.8,  5032.8, -24.8,
                 5030.4, -28.8,  5029.2, -34.8,
                 4970.8, -34.8,  4969.6, -28.8,
                 5010.4, -40.0,  5020.0, 27.2,
                 5057.6, 27.2,   4942.4, 27.2,
                 4980.0, 27.2,   4940.0, 0.0);
    for (int i = 0; i < 26; i++) {
        verts[i].x = coords[i * 2];
        verts[i].y = coords[i * 2 + 1];
    }

    gecko_memset(lines, 0, sizeof(state->stage_lines));
    gecko_memset(joint, 0, sizeof(*joint));
    gecko_memset(coll, 0, sizeof(*coll));

    for (int i = 0; i < 23; i++) {
        lines[i].prev_id0 = -1;
        lines[i].next_id0 = -1;
        lines[i].prev_id1 = -1;
        lines[i].next_id1 = -1;
    }

    /* Floors (0..5): left ledge, center floor, L/T/R platforms, right ledge */
    warmup_set_line(&lines[0], 6, 25, 17, 1, 1, 0x0200);
    warmup_set_line(&lines[1], 25, 8, 0, 5, 1, 0x0000);
    warmup_set_line(&lines[2], 23, 24, -1, -1, 1, 0x0100);
    warmup_set_line(&lines[3], 0, 1, -1, -1, 1, 0x0100);
    warmup_set_line(&lines[4], 21, 22, -1, -1, 1, 0x0100);
    warmup_set_line(&lines[5], 8, 7, 1, 16, 1, 0x0200);

    /* Underside ceilings (6..10) */
    warmup_set_line(&lines[6], 2, 3, 18, 17, 2, 0);
    warmup_set_line(&lines[7], 12, 18, 11, 21, 2, 0);
    warmup_set_line(&lines[8], 13, 11, 22, 11, 2, 0);
    warmup_set_line(&lines[9], 17, 20, 12, 22, 2, 0);
    warmup_set_line(&lines[10], 4, 5, 16, 14, 2, 0);

    /* Right walls (11..16) */
    warmup_set_line(&lines[11], 11, 12, 8, 7, 4, 0);
    warmup_set_line(&lines[12], 16, 17, 13, 9, 4, 0);
    warmup_set_line(&lines[13], 15, 16, 15, 12, 4, 0);
    warmup_set_line(&lines[14], 5, 9, 10, 15, 4, 0);
    warmup_set_line(&lines[15], 9, 15, 14, 13, 4, 0);
    warmup_set_line(&lines[16], 7, 4, 5, 10, 4, 0);

    /* Left walls (17..22) */
    warmup_set_line(&lines[17], 3, 6, 6, 0, 8, 0);
    warmup_set_line(&lines[18], 10, 2, 19, 6, 8, 0);
    warmup_set_line(&lines[19], 14, 10, 20, 18, 8, 0);
    warmup_set_line(&lines[20], 19, 14, 21, 19, 8, 0);
    warmup_set_line(&lines[21], 18, 19, 7, 20, 8, 0);
    warmup_set_line(&lines[22], 20, 13, 9, 8, 8, 0);

    coll->verts = verts;
    coll->vert_count = 26;
    coll->lines = lines;
    coll->line_count = 23;
    coll->ranges[0].start = 0;  /* floors + ledges + platforms */
    coll->ranges[0].count = 6;
    coll->ranges[1].start = 6;  /* ceilings */
    coll->ranges[1].count = 5;
    coll->ranges[2].start = 11; /* right walls */
    coll->ranges[2].count = 6;
    coll->ranges[3].start = 17; /* left walls */
    coll->ranges[3].count = 6;
    coll->joints = joint;
    coll->joint_count = 1;

    for (int i = 0; i < 5; i++) {
        joint->ranges[i] = coll->ranges[i];
    }
    GECKO_FLOATS(bounds, 4925.2, -46.4, 5074.8, 60.8);
    joint->left_bound = bounds[0];
    joint->bottom_bound = bounds[1];
    joint->right_bound = bounds[2];
    joint->top_bound = bounds[3];
    joint->vtx_start = 0;
    joint->vtx_count = 26;

    uint8_t *si = stage_info;
    *(volatile uint32_t *)(uintptr_t)(si + WARMUP_SI_GRKIND) = WARMUP_STAGE_GRKIND;
    *(volatile uint32_t *)(uintptr_t)(si + 0x6B0u) = 0; /* no scale param */
    *(volatile uint32_t *)(uintptr_t)(si + 0x6ACu) = (uint32_t)(uintptr_t)coll;
    mpLibLoad(coll);
    mpLib_80058820();

    GECKO_FLOAT(fixed_zoom, 1.0);
    Ground_801C3950(fixed_zoom);

    GECKO_FLOATS(blast, 4000.0, 6000.0, 1000.0, -1000.0);
    Ground_801C39A0(blast[0]);
    Ground_801C39B0(blast[1]);
    Ground_801C3980(blast[2]);
    Ground_801C3990(blast[3]);

    state->stage_ready = 1;
    return true;
}

static bool warmup_create_camera(WarmUpState *state) {
    uint32_t css_cam_addr = warmup_current_css_cam();
    if (!warmup_valid_ptr(css_cam_addr)) {
        return false;
    }

    HSD_GObj *css_cam = (HSD_GObj *)(uintptr_t)css_cam_addr;
    if (css_cam->hsd_obj == NULL) {
        return false;
    }
    void *cobj = css_cam->hsd_obj;
    state->css_cam_gobj = css_cam_addr;

    HSD_CObjGetEyePosition(cobj, &state->cam_eye);
    HSD_CObjGetInterest(cobj, &state->cam_interest);
    state->cam_has_up =
        (HSD_CObjGetUpVector(cobj, &state->cam_up) != 0) ? 1u : 0u;
    state->cam_fov = HSD_CObjGetFov(cobj);
    state->cam_near = HSD_CObjGetNear(cobj);
    state->cam_far = HSD_CObjGetFar(cobj);
    state->cam_aspect = HSD_CObjGetAspect(cobj);

    state->camera_ready = 1;
    return true;
}

static void warmup_update_camera(WarmUpState *state) {
    HSD_GObj *css_cam = (HSD_GObj *)(uintptr_t)state->css_cam_gobj;
    if (css_cam == NULL || css_cam->hsd_obj == NULL) {
        return;
    }
    void *cobj = css_cam->hsd_obj;
    GECKO_FLOATS(view, 5000.0, 32.0, 195.0, 5000.0, 20.0, 0.0);
    GECKO_FLOATS(params, 1.0, 1000.0);
    GECKO_FLOATS(frustum, 0.84331862, -0.19781548, -0.69408940, 0.69408940);
    GECKO_FLOATS(up_vec, 0.0, 1.0, 0.0);

    Vec3 eye;
    eye.x = view[0];
    eye.y = view[1];
    eye.z = view[2];
    Vec3 interest;
    interest.x = view[3];
    interest.y = view[4];
    interest.z = view[5];
    Vec3 up;
    up.x = up_vec[0];
    up.y = up_vec[1];
    up.z = up_vec[2];

    HSD_CObjSetEyePosition(cobj, &eye);
    HSD_CObjSetInterest(cobj, &interest);
    HSD_CObjSetUpVector(cobj, &up);
    HSD_CObjSetNear(cobj, params[0]);
    HSD_CObjSetFar(cobj, params[1]);
    HSD_CObjSetFrustum(cobj, frustum[0], frustum[1], frustum[2], frustum[3]);
    HSD_CObjSetMtxDirty(cobj);
}

static void warmup_enable_camera(WarmUpState *state) {
    (void)state;
}

static void warmup_disable_camera(WarmUpState *state) {
    HSD_GObj *css_cam = (HSD_GObj *)(uintptr_t)state->css_cam_gobj;
    if (css_cam == NULL || css_cam->hsd_obj == NULL) {
        return;
    }
    void *cobj = css_cam->hsd_obj;
    HSD_CObjSetEyePosition(cobj, &state->cam_eye);
    HSD_CObjSetInterest(cobj, &state->cam_interest);
    if (state->cam_has_up != 0) {
        HSD_CObjSetUpVector(cobj, &state->cam_up);
    }
    HSD_CObjSetNear(cobj, state->cam_near);
    HSD_CObjSetFar(cobj, state->cam_far);
    HSD_CObjSetPerspective(cobj, state->cam_fov, state->cam_aspect);
    HSD_CObjSetMtxDirty(cobj);
}

static bool warmup_init_systems(WarmUpState *state);

static bool warmup_load_stage_heap(WarmUpState *state) {
    WarmUpHeapScope scope;
    warmup_heap_enter(state, &scope);
    bool ok = warmup_load_stage(state);
    warmup_heap_leave(&scope);
    return ok;
}

static bool warmup_init_systems_heap(WarmUpState *state) {
    WarmUpHeapScope scope;
    warmup_heap_enter(state, &scope);
    bool ok = warmup_init_systems(state);
    warmup_heap_leave(&scope);
    return ok;
}

static bool warmup_spawn_fighter_heap(WarmUpState *state,
                                      bool enable_input_now) {
    WarmUpHeapScope scope;
    warmup_char_heap_enter(state, &scope);
    bool ok = warmup_spawn_fighter(state, enable_input_now);
    warmup_heap_leave(&scope);
    return ok;
}

static void warmup_destroy_fighter_heap(WarmUpState *state) {
    WarmUpHeapScope scope;
    warmup_heap_enter(state, &scope);
    warmup_destroy_fighter(state);
    warmup_heap_leave(&scope);
}

static void warmup_teleport_fighter_heap(WarmUpState *state, HSD_GObj *entity) {
    WarmUpHeapScope scope;
    warmup_heap_enter(state, &scope);
    warmup_teleport_entity(entity);
    warmup_heap_leave(&scope);
}

static bool warmup_init_systems(WarmUpState *state) {
    /* Load the shared fighter/player data and initialize the fighter systems.
     * Character data is loaded on demand by Fighter_Create. */
    Camera_Init(16);
    lbRefract_800222A4();
    lb_8000FCDC();
    efLib_Init();
    warmup_clear_ptcl_banks();
    efAsync_LoadSync(0);
    efAsync_LoadSync(0x1F);
    Player_80036DD8();
    Player_80036DA4();
    state->lights_ready = 1u;
    warmup_reserve_fighter_pairs(state);
    *(volatile uint32_t *)(uintptr_t)0x804D7050u = 0x804A2F08u;
    sfx_initCrowdSFX((void *)(uintptr_t)0x804A2F08u);
    ftCo_800C06C0();
    mpColl_80041C78();
    Ground_801C0378(0x40);
    Item_80266FA8();
    Item_80266FCC();
    state->systems_ready = 1;
    return true;
}

static void warmup_load_fighter_sfx(WarmUpState *state) {
    if (state->ssm_loaded_char == state->character) {
        return;
    }
    uint64_t mask = lbAudioAx_80026E84(state->character);
    if (mask != 0) {
        lbAudioAx_80026F2C(4u);
        lbAudioAx_8002702C(4u, mask);
        lbAudioAx_80027168();
        lbAudioAx_80027648();
    }
    state->ssm_loaded_char = state->character;
}

static HSD_GObj *warmup_find_fighter_light_gobj(void) {
    uint32_t heads_ptr = *(volatile uint32_t *)(uintptr_t)0x804D782Cu;
    if (!warmup_valid_ptr(heads_ptr)) {
        return NULL;
    }
    HSD_GObj *g = ((HSD_GObj **)(uintptr_t)heads_ptr)[3];
    while (warmup_valid_ptr((uint32_t)(uintptr_t)g)) {
        if (g->classifier == 12u) {
            return g;
        }
        g = g->next;
    }
    return NULL;
}

static void warmup_ensure_fighter_lights_heap(WarmUpState *state) {
    if (state->lights_ready != 0u &&
        warmup_find_fighter_light_gobj() != NULL) {
        return;
    }
    WarmUpHeapScope scope;
    warmup_heap_enter(state, &scope);
    for (int guard = 0; guard < 16; guard++) {
        HSD_GObj *old_light = warmup_find_fighter_light_gobj();
        if (old_light == NULL) {
            break;
        }
        HSD_GObjFree(old_light);
    }
    ftCo_8009F4A4();
    warmup_heap_leave(&scope);
    state->lights_ready = 1u;
}

static void warmup_activate(WarmUpState *state) {
    if (state->active) {
        return;
    }
    warmup_evacuate_fighter_plink();
    if (warmup_create_data_heap(state) < 0) {
        return;
    }
    if (!state->stage_ready && !warmup_load_stage_heap(state)) {
        return;
    }
    if (!state->camera_ready && !warmup_create_camera(state)) {
        return;
    }
    if (!warmup_read_selection(state)) {
        return;
    }
    warmup_load_fighter_sfx(state);
    if (!state->systems_ready && !warmup_init_systems_heap(state)) {
        return;
    }
    warmup_ensure_fighter_lights_heap(state);
    if (!warmup_spawn_fighter_heap(state, false)) {
        return;
    }
    state->has_loaded_char = 1;

    warmup_enable_camera(state);
    state->active = 1;
    warmup_reset_input_delay(state);
    lbAudioAx_800237A8(WARMUP_SFX_START, 0x7F, 0x40);
    state->suppress_inputs = 1;
    state->respawn_timer = 0;
}

static void warmup_deactivate(WarmUpState *state) {
    if (state->active) {
        warmup_destroy_fighter_heap(state);
        if (state->systems_ready) {
            lb_8000FA94();
        }
        state->active = 0;
        lbAudioAx_800237A8(WARMUP_SFX_END, 0x7F, 0x40);
    }
    if (state->camera_ready) {
        warmup_disable_camera(state);
    }
    state->wait_first_land = 0u;
    state->first_land_timer = 0u;
    state->suppress_inputs = 1;
    warmup_reset_input_delay(state);
}

static bool warmup_entity_pos(const HSD_GObj *entity, Vec3 *out) {
    uint32_t fp_addr = (uint32_t)(uintptr_t)entity->user_data;
    if (!warmup_valid_ptr(fp_addr)) {
        return false;
    }
    *out = *(const volatile Vec3 *)(uintptr_t)(fp_addr + 0xB0u);
    return true;
}

static void warmup_respawn_if_needed(WarmUpState *state) {
    if (state->respawn_timer != 0) {
        state->respawn_timer--;
        return;
    }

    HSD_GObj *entity0 = (HSD_GObj *)Player_GetEntityAtIndex(0, 0);
    if (!warmup_valid_ptr((uint32_t)(uintptr_t)entity0)) {
        warmup_spawn_fighter_heap(state, true);
        state->respawn_timer = 60;
        return;
    }

    HSD_GObj *entity1 = (HSD_GObj *)Player_GetEntityAtIndex(0, 1);
    bool sub_active = warmup_valid_ptr((uint32_t)(uintptr_t)entity1) &&
                      !warmup_fighter_is_sleeping(entity1);

    Vec3 pos;
    if (warmup_entity_pos(entity0, &pos) && warmup_pos_oob(&pos)) {
        warmup_teleport_fighter_heap(state, entity0);
        if (sub_active) {
            warmup_teleport_fighter_heap(state, entity1);
        }
        state->respawn_timer = 15;
        return;
    }

    if (sub_active && warmup_entity_pos(entity1, &pos) && warmup_pos_oob(&pos)) {
        warmup_teleport_fighter_heap(state, entity1);
        state->respawn_timer = 15;
    }
}

/* Owns and publishes the inline state.  Runs after the pad buffers are
 * renewed, before the CSS reads them. */
void warmup_pad_tick(void) {
    WarmUpState *state = warmup_state_owner();
    if (state->magic != WARMUP_MAGIC) {
        gecko_memset(state, 0, sizeof(*state));
        state->magic = WARMUP_MAGIC;
        state->prev_start = 1u;
        state->ssm_loaded_char = 0xFFu;
        state->helper_subtext_idx = -1;
    }
    gecko_publish_state(state);

    warmup_abandon_if_needed(state);
    if (!warmup_is_online_css()) {
        return;
    }
    if (!state->input_delay_configured) {
        state->input_delay_frames = warmup_query_input_delay();
        state->input_delay_configured = 1u;
        warmup_reset_input_delay(state);
    }

    uint8_t port = *mnCharSel_804D6CF0;
    if (port >= 4u) {
        port = 0;
    }
    bool start_held = HSD_PadMasterStatus[port].err == 0 &&
                      (HSD_PadMasterStatus[port].button & HSD_PAD_START) != 0;
    bool start_pressed = start_held && state->prev_start == 0;
    state->prev_start = start_held ? 1u : 0u;

    bool searching = warmup_is_searching();
    if (!searching) {
        state->auto_opened = 0;
    }

    if (state->active) {
        *(volatile int32_t *)(uintptr_t)WARMUP_MPCOLL_FRAME_ADDR += 1;
        if (start_pressed || warmup_connection_finished()) {
            state->pending_deactivate = 1;
        }
        state->suppress_inputs = 1;
        warmup_apply_input_delay(state, port);
        warmup_apply_raw_input_delay(state, port);
    } else {
        if (state->input_delay_primed || state->input_delay_raw_primed) {
            warmup_reset_input_delay(state);
        }
        if (!state->pending_activate &&
            searching && (start_pressed || !state->auto_opened)) {
            state->pending_activate = 1;
            state->auto_opened = 1;
            state->suppress_inputs = 1;
        }
    }

    if (state->suppress_inputs) {
        for (int i = 0; i < 4; i++) {
            warmup_clear_pad(&HSD_PadCopyStatus[i]);
        }
        if (!state->active && !state->pending_activate && !start_held) {
            state->suppress_inputs = 0;
        }
    }

}

static void warmup_update_helper_text(WarmUpState *state) {
    if (!warmup_is_online_css()) {
        return;
    }
    uint32_t cssdt = warmup_cssdt();
    if (cssdt == 0u) {
        return;
    }
    uint32_t text_addr = *(volatile uint32_t *)(uintptr_t)(cssdt + 0x08u);
    if (!warmup_valid_ptr(text_addr)) {
        return;
    }
    if (text_addr != state->helper_text_struct) {
        state->helper_text_struct = text_addr;
        state->helper_subtext_idx = -1;
        state->helper_text_shown = 0u;
    }

    if (warmup_is_searching()) {
        GECKO_STR(msg, "Press START to toggle warmup");
        if (state->helper_subtext_idx < 0) {
            GECKO_FLOATS(layout, 70.0, 152.5, 0.4);
            int idx = HSD_SisLib_803A6B98((void *)(uintptr_t)text_addr,
                                          layout[0], layout[1], msg);
            if (idx >= 0) {
                HSD_SisLib_803A7548((void *)(uintptr_t)text_addr, idx,
                                    layout[2], layout[2]);
                uint32_t color = 0x8E9196FFu;
                HSD_SisLib_803A74F0((void *)(uintptr_t)text_addr, idx, &color);
                state->helper_subtext_idx = idx;
                state->helper_text_shown = 1u;
            }
        } else if (!state->helper_text_shown) {
            HSD_SisLib_803A70A0((void *)(uintptr_t)text_addr,
                                state->helper_subtext_idx, msg);
            state->helper_text_shown = 1u;
        }
    } else if (state->helper_subtext_idx >= 0 && state->helper_text_shown) {
        GECKO_STR(empty, "");
        HSD_SisLib_803A70A0((void *)(uintptr_t)text_addr,
                            state->helper_subtext_idx, empty);
        state->helper_text_shown = 0u;
    }
}

/* Runs once per screen render, after GObj procs and before the scene render. */
void warmup_frame_tick(void) {
    WarmUpState *state = (WarmUpState *)gecko_read_published_state();
    if (state == NULL || state->magic != WARMUP_MAGIC) {
        return;
    }

    warmup_abandon_if_needed(state);
    if (!warmup_is_css()) {
        return;
    }
    warmup_update_helper_text(state);

    if (state->pending_deactivate) {
        state->pending_deactivate = 0;
        warmup_deactivate(state);
        return;
    }
    if (state->pending_activate) {
        if (state->active || !warmup_is_searching()) {
            state->pending_activate = 0;
        } else if (!warmup_allm_busy()) {
            state->pending_activate = 0;
            warmup_activate(state);
        }
    }

    if (!state->active) {
        if (state->has_loaded_char && !warmup_is_searching()) {
            warmup_reset_character_caches(state);
            warmup_release_parsed_allm_entries();
            state->has_loaded_char = 0;
        }
        return;
    }
    if (warmup_connection_finished()) {
        warmup_deactivate(state);
        if (state->has_loaded_char && !warmup_is_searching()) {
            warmup_reset_character_caches(state);
            warmup_release_parsed_allm_entries();
            state->has_loaded_char = 0;
        }
        return;
    }

    if (state->wait_first_land) {
        bool landed = false;
        HSD_GObj *entity0 = (HSD_GObj *)Player_GetEntityAtIndex(0, 0);
        if (warmup_valid_ptr((uint32_t)(uintptr_t)entity0)) {
            uint32_t fp_addr = (uint32_t)(uintptr_t)entity0->user_data;
            if (warmup_valid_ptr(fp_addr) &&
                *(volatile uint32_t *)(uintptr_t)(fp_addr + 0xE0u) == 0u) {
                landed = true;
            }
        }
        if (landed || state->first_land_timer == 0u) {
            ftLib_EnableAllInput();
            state->wait_first_land = 0u;
            state->first_land_timer = 0u;
        } else {
            state->first_land_timer--;
        }
    }

    lb_800115F4();
    warmup_respawn_if_needed(state);
}

void warmup_draw_stage(void);

static void warmup_render_gx_passes(HSD_GObj **gx_heads,
                                    volatile uint32_t *cur_gobj, int first_pass,
                                    int last_pass) {
    for (int pass_mode = 1; pass_mode >= 0; pass_mode--) {
        Camera_80031074((uint8_t)pass_mode);
        int max_link = (pass_mode != 0) ? 6 : 8;
        for (int i = first_pass; i <= last_pass; i++) {
            for (int link = 5; link <= max_link; link++) {
                HSD_GObj *cur = gx_heads[link];
                while (warmup_valid_ptr((uint32_t)(uintptr_t)cur)) {
                    HSD_GObj *next = cur->next_gx;
                    if (cur->render_cb != NULL) {
                        uint32_t saved_gobj = *cur_gobj;
                        *cur_gobj = (uint32_t)(uintptr_t)cur;
                        ((void (*)(HSD_GObj *, intptr_t))cur->render_cb)(cur, i);
                        *cur_gobj = saved_gobj;
                    }
                    cur = next;
                }
            }
        }
    }
}

/* Replaces the no-op HSD_Init_803755A8 tail.  The CSS camera has already
 * rendered the menu links; clear depth and draw opaque fighters, the
 * alpha-blended stage, and XLU effects over the CSS, then restore camera. */
void warmup_render_tail(void) {
    if (HSD_GetCurrentRenderPass() != 0 /* HSD_RP_SCREEN */) {
        return;
    }
    WarmUpState *state = (WarmUpState *)gecko_read_published_state();
    if (state == NULL || state->magic != WARMUP_MAGIC || !state->active) {
        return;
    }
    HSD_GObj *css_cam = (HSD_GObj *)(uintptr_t)state->css_cam_gobj;
    if (css_cam == NULL || css_cam->hsd_obj == NULL) {
        return;
    }
    /* Melee normally resets x5AC.cleared[0] via lbShadow; without shadows,
     * reset it each frame so ftDrawCommon reapplies DObj visibility changes. */
    for (int i = 0; i < 2; i++) {
        HSD_GObj *entity = (HSD_GObj *)Player_GetEntityAtIndex(0, i);
        if (warmup_valid_ptr((uint32_t)(uintptr_t)entity) &&
            warmup_valid_ptr((uint32_t)(uintptr_t)entity->user_data) &&
            !warmup_fighter_is_sleeping(entity)) {
            ftParts_800750C8(entity->user_data, 0, 0);
        }
    }
    warmup_update_camera(state);
    if (HSD_CObjSetCurrent(css_cam->hsd_obj)) {
        HSD_CObjEraseScreen(css_cam->hsd_obj, 0, 0, 1);
        HSD_LObjSetupInit(css_cam->hsd_obj);
        uint32_t gxlink_ptr = *(volatile uint32_t *)(uintptr_t)0x804D7824u;
        volatile uint32_t *cur_gobj =
            (volatile uint32_t *)(uintptr_t)0x804D7814u;
        if (warmup_valid_ptr(gxlink_ptr)) {
            HSD_GObj **gx_heads = (HSD_GObj **)(uintptr_t)gxlink_ptr;
            warmup_render_gx_passes(gx_heads, cur_gobj, 0, 1);
            warmup_draw_stage();
            HSD_LObjSetupInit(css_cam->hsd_obj);
            warmup_render_gx_passes(gx_heads, cur_gobj, 2, 2);
        } else {
            warmup_draw_stage();
        }
        HSD_CObjEndCurrent();
    }
    warmup_disable_camera(state);
}

#define GX_QUADS 0x80

static inline void warmup_gx_position3f32(float x, float y, float z) {
    *(volatile float *)(uintptr_t)0xCC008000u = x;
    *(volatile float *)(uintptr_t)0xCC008000u = y;
    *(volatile float *)(uintptr_t)0xCC008000u = z;
}

static inline void warmup_gx_end(void) {
    (void)0;
}

__attribute__((noinline)) static void warmup_draw_quad(float x0, float y0, float z0, float x1, float y1,
                             float z1, float x2, float y2, float z2, float x3,
                             float y3, float z3) {
    GXBegin(GX_QUADS, 0, 4);
    warmup_gx_position3f32(x0, y0, z0);
    warmup_gx_position3f32(x1, y1, z1);
    warmup_gx_position3f32(x2, y2, z2);
    warmup_gx_position3f32(x3, y3, z3);
    warmup_gx_end();
}

static void warmup_setup_stage_blend(const uint32_t *color) {
    mpLib_SetupDraw(color);
    GXSetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_NOOP);
    GXSetZMode(GX_ENABLE, GX_EQUAL, GX_DISABLE);
}

static void warmup_draw_stage_box_faces(float xa, float xb, float yt, float yb,
                                        float z0, float z1, bool setup_blend,
                                        uint32_t c_top, uint32_t c_near,
                                        uint32_t c_side) {
    if (setup_blend) {
        warmup_setup_stage_blend(&c_top);
    }
    warmup_draw_quad(xa, yt, z0, xb, yt, z0, xb, yt, z1, xa, yt, z1); /* top */

    if (setup_blend) {
        warmup_setup_stage_blend(&c_near);
    }
    warmup_draw_quad(xa, yt, z0, xa, yb, z0, xb, yb, z0, xb, yt, z0); /* near */

    if (setup_blend) {
        warmup_setup_stage_blend(&c_side);
    }
    warmup_draw_quad(xb, yt, z1, xb, yb, z1, xa, yb, z1, xa, yt, z1); /* far */
    warmup_draw_quad(xa, yt, z1, xa, yb, z1, xa, yb, z0, xa, yt, z0); /* left */
    warmup_draw_quad(xb, yt, z0, xb, yb, z0, xb, yb, z1, xb, yt, z1); /* right */
}

static inline void warmup_stage_slab_verts(int i, int *ia, int *ib) {
    if (i == 0) {
        *ia = 6;
        *ib = 7;
    } else if (i == 1) {
        *ia = 23;
        *ib = 24;
    } else if (i == 2) {
        *ia = 0;
        *ib = 1;
    } else {
        *ia = 21;
        *ib = 22;
    }
}

void warmup_draw_stage(void) {
    WarmUpState *state = (WarmUpState *)gecko_read_published_state();
    if (state == NULL || state->magic != WARMUP_MAGIC || !state->active ||
        !state->stage_ready || !warmup_is_css()) {
        return;
    }

    void *cobj = HSD_CObjGetCurrent();
    if (cobj == NULL) {
        return;
    }

    float view[3][4];
    HSD_CObjGetViewingMtx(cobj, (float *)view);
    GXClearVtxDesc();
    GXSetVtxDesc(GX_VA_POS, GX_DIRECT);
    GXSetVtxAttrFmt(0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
    GXSetCurrentMtx(0);
    GXLoadPosMtxImm((float *)view, 0);
    HSD_StateSetCullMode(GX_CULL_NONE);

    GECKO_FLOATS(dims, 20.0, -20.0, 4.0, 2.0);
    float z0 = dims[0];
    float z1 = dims[1];
    WarmUpVec2 *verts = state->stage_verts;

    uint32_t c_top = 0x9BB0E098u;
    uint32_t c_near = 0x586A88B0u;
    uint32_t c_side = 0x3E4B6288u;

    /* Pass 1: depth-only prepass writes closest surface Z without color. */
    mpLib_SetupDraw(&c_top);
    GXSetColorUpdate(GX_DISABLE);
    GXSetZMode(GX_ENABLE, GX_LEQUAL, GX_ENABLE);
    for (int i = 0; i < 4; i++) {
        int ia, ib;
        warmup_stage_slab_verts(i, &ia, &ib);
        float xa = verts[ia].x;
        float xb = verts[ib].x;
        float yt = verts[ia].y;
        float yb = yt - (i == 0 ? dims[2] : dims[3]);
        warmup_draw_stage_box_faces(xa, xb, yt, yb, z0, z1, false, c_top,
                                    c_near, c_side);
    }

    /* Pass 2: blend only frontmost pixels (Z == Zbuffer) once over the CSS. */
    GXSetColorUpdate(GX_ENABLE);
    for (int i = 0; i < 4; i++) {
        int ia, ib;
        warmup_stage_slab_verts(i, &ia, &ib);
        float xa = verts[ia].x;
        float xb = verts[ib].x;
        float yt = verts[ia].y;
        float yb = yt - (i == 0 ? dims[2] : dims[3]);
        warmup_draw_stage_box_faces(xa, xb, yt, yb, z0, z1, true, c_top,
                                    c_near, c_side);
    }

    GXSetColorUpdate(GX_ENABLE);
    HSD_StateInvalidate(-1);
}
