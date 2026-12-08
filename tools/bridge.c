#define _POSIX_C_SOURCE 200809L
// PocketCat host bridge — the C half of the narrow ABI in include/bridge.rh.
//
// One thread, one loop: the .rn core calls pk_poll_kind() once per frame;
// that pumps the UI (ui_pump in ui_host.c), which pushes user actions into
// the queue and renders the current slot table. pk_set() is the core
// pushing display state after every action/tick.
#include "bridge.h"

#include <time.h>

static int64_t pc_slots[PC_SLOT_MAX];
static int64_t q_kind[PC_QUEUE_MAX];
static int64_t q_a[PC_QUEUE_MAX];
static int64_t q_b[PC_QUEUE_MAX];
static int q_head = 0;
static int q_tail = 0;
static int64_t last_a = 0;
static int64_t last_b = 0;

void bridge_push(int64_t kind, int64_t a, int64_t b) {
    int next = (q_tail + 1) % PC_QUEUE_MAX;
    if (next == q_head) {
        return; /* queue full — drop (should not happen for clicks) */
    }
    q_kind[q_tail] = kind;
    q_a[q_tail] = a;
    q_b[q_tail] = b;
    q_tail = next;
}

int64_t pc_slot(int64_t slot) {
    if (slot < 0 || slot >= PC_SLOT_MAX) {
        return 0;
    }
    return pc_slots[slot];
}

/* ---- narrow ABI called from the .rn core -------------------------------- */

int64_t pk_poll_kind(void) {
    if (ui_pump() != 0) {
        return -1;
    }
    if (q_head == q_tail) {
        return 0;
    }
    last_a = q_a[q_head];
    last_b = q_b[q_head];
    int64_t kind = q_kind[q_head];
    q_head = (q_head + 1) % PC_QUEUE_MAX;
    return kind;
}

int64_t pk_poll_a(void) { return last_a; }
int64_t pk_poll_b(void) { return last_b; }

int64_t pk_set(int64_t slot, int64_t v) {
    if (slot >= 0 && slot < PC_SLOT_MAX) {
        pc_slots[slot] = v;
    }
    return 0;
}

int64_t pk_sleep_ms(int64_t ms) {
    if (ms <= 0) {
        return 0;
    }
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (ms % 1000) * 1000000L;
    nanosleep(&ts, 0);
    return 0;
}
