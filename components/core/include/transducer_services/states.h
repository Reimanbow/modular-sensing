/**
 * @file transducer_services/states.h
 *
 * TIM and TransducerChannel operating states (5.5.1, Figure 10, Figure 11)
 * and data transmission modes (5.11.2, Table 6).
 */
#ifndef TRANSDUCER_STATES_H
#define TRANSDUCER_STATES_H

#include <args/basic_types.h>

// TIM operating states (Figure 11)
typedef enum {
    TIM_STATE_INITIALIZATION,   // Power-up or reset; transitions to Active
    TIM_STATE_ACTIVE,           // Normal operation
    TIM_STATE_SLEEP,            // Low-power; only Wake-up command accepted
} tim_state_t;

// TransducerChannel operating states (Figure 10)
typedef enum {
    TC_STATE_IDLE,              // After initialization; accepts most commands
    TC_STATE_OPERATING,         // Active data acquisition/output
} tc_state_t;

// Data transmission mode (Table 6)
typedef enum {
    XMIT_MODE_RESERVED      = 0,
    XMIT_MODE_ON_COMMAND    = 1,   // Only when commanded
    XMIT_MODE_BUFFER_FULL   = 2,   // Streaming when a buffer is full
    XMIT_MODE_INTERVAL      = 3,   // Streaming at a fixed interval
    // 4-127: Reserved
    // 128-255: Open to manufacturers
} xmit_mode_t;

#endif /* TRANSDUCER_STATES_H */