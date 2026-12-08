// Desktop/CI stand-in for the Android bridge (bridge.c).
// pk_poll_kind returns -1 on the first call, so main.rn prints its smoke
// output and exits without entering the host loop.
#include <stdint.h>

int64_t pk_poll_kind(void) { return -1; }
int64_t pk_poll_a(void) { return 0; }
int64_t pk_poll_b(void) { return 0; }
int64_t pk_set(int64_t slot, int64_t v) {
    (void)slot;
    (void)v;
    return 0;
}
int64_t pk_sleep_ms(int64_t ms) {
    (void)ms;
    return 0;
}
