/* Shared host bridge interface (tools/bridge.c + tools/ui_host.c).
 * Slot ids and action kinds mirror include/bridge.rh. */
#ifndef POCKETCAT_BRIDGE_H
#define POCKETCAT_BRIDGE_H

#include <stdint.h>

#define PC_SLOT_MAX 1024
#define PC_QUEUE_MAX 64

/* action kinds — shared with act() in main.rn */
#define PC_ACT_OPEN_SCENE 1
#define PC_ACT_NEW_SCENE 2
#define PC_ACT_PLAY 3
#define PC_ACT_SAVE 4
#define PC_ACT_LOAD 5
#define PC_ACT_ARG0 6
#define PC_ACT_ARG1 7
#define PC_ACT_DEL_OBJ 8
#define PC_ACT_ADD_OBJ 9
#define PC_ACT_COSTUME 10
#define PC_ACT_ADD_BLOCK 11
#define PC_ACT_VAR_ADD 12
#define PC_ACT_VAR_DELTA 13
#define PC_ACT_VAR_SHOW 14
#define PC_ACT_VAR_HIDE 15
#define PC_ACT_STOP 16
#define PC_ACT_RESET 17
#define PC_ACT_STEP 18
#define PC_ACT_SET_EVENT 19
#define PC_ACT_TOUCH 20

/* slot ids — shared with pk_flush() in include/bridge.rh */
#define PC_SLOT_SCENE 0
#define PC_SLOT_STATUS 1
#define PC_SLOT_ARG0 2
#define PC_SLOT_ARG1 3
#define PC_SLOT_RUNNING 4
#define PC_SLOT_RUNSCENE 5
#define PC_SLOT_BRN 6
#define PC_SLOT_EVENT 7
#define PC_SLOT_SC_E 10          /* 10..15 */
#define PC_SLOT_OBJ_EDIT 20      /* 20..58: 3 * 13, edited scene */
#define PC_SLOT_OBJ_RUN 60       /* 60..97: 3 * 13, running scene */
#define PC_SLOT_VAR_EDIT 100     /* 100..107: 4 * 2 */
#define PC_SLOT_BRICK_N 110
#define PC_SLOT_BRICKS 111       /* 111..430: 40 * 8 */
#define PC_SLOT_OB_E_ALL 200     /* 200..217 */

void bridge_push(int64_t kind, int64_t a, int64_t b);
int64_t pc_slot(int64_t slot);

/* Implemented by the platform UI (tools/ui_host.c): render one frame from
 * the slot table, poll input into the action queue. Returns nonzero when
 * the window/activity wants to close. */
int ui_pump(void);

#endif /* POCKETCAT_BRIDGE_H */
