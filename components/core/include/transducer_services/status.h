/**
 * @file transducer_services/status.h
 *
 * Status register bit definitions (5.16, Table 8)
 *
 * Two 32-bit status registers exist for the TIM and each TransducerChannel:
 *   - Condition register: current state (read via Read Status-Condition Register)
 *   - Event register: latched state since last clear (read via Read Status-Event Register)
 */
#ifndef TRANSDUCER_STATUS_H
#define TRANSDUCER_STATUS_H

#include <args/basic_types.h>

// Status register bit positions (Table 8)
// Applicable to both TIM and TransducerChannel unless noted
typedef enum {
    STATUS_BIT_SERVICE_REQUEST      = (1U << 0),  // Required
    STATUS_BIT_TEDS_CHANGED         = (1U << 1),  // Optional
    STATUS_BIT_INVALID_COMMAND      = (1U << 2),  // Required (TIM only; Reserved for TC)
    STATUS_BIT_COMMAND_REJECTED     = (1U << 3),  // Required
    STATUS_BIT_MISSED_DATA_EVENT    = (1U << 4),  // See 5.16.5
    STATUS_BIT_DATA_EVENT           = (1U << 5),  // See 5.16.6
    STATUS_BIT_HARDWARE_ERROR       = (1U << 6),  // See 5.16.7
    STATUS_BIT_NOT_OPERATIONAL      = (1U << 7),  // Required
    STATUS_BIT_PROTOCOL_ERROR       = (1U << 8),  // Required (TIM only; Reserved for TC)
    STATUS_BIT_DATA_AVAILABLE       = (1U << 9),  // Optional
    STATUS_BIT_BUSY                 = (1U << 10), // Optional
    STATUS_BIT_FAILED_CALIBRATION   = (1U << 11), // Optional
    STATUS_BIT_FAILED_SELF_TEST     = (1U << 12), // Optional
    STATUS_BIT_DATA_OVER_UNDER      = (1U << 13), // Optional
    STATUS_BIT_CORRECTIONS_DISABLED = (1U << 14), // Optional
    STATUS_BIT_CONSUMABLES_EXHAUST  = (1U << 15), // Optional
    // Bit 16: Reserved for TIM, Not-the-first-read for TC (Required)
    STATUS_BIT_NOT_FIRST_READ       = (1U << 16), // TC only (Required)
    // Bits 17-23: Reserved
    // Bits 24-31: Open to manufacturers
} status_bit_t;

// Masks for required bits
#define STATUS_REQUIRED_TIM_MASK    \
    (STATUS_BIT_SERVICE_REQUEST   | \
     STATUS_BIT_INVALID_COMMAND   | \
     STATUS_BIT_COMMAND_REJECTED  | \
     STATUS_BIT_NOT_OPERATIONAL   | \
     STATUS_BIT_PROTOCOL_ERROR)

#define STATUS_REQUIRED_TC_MASK     \
    (STATUS_BIT_SERVICE_REQUEST   | \
     STATUS_BIT_COMMAND_REJECTED  | \
     STATUS_BIT_NOT_OPERATIONAL   | \
     STATUS_BIT_NOT_FIRST_READ)

// Bits reserved (shall be reported as zero)
#define STATUS_RESERVED_MASK  (0x00FE0000U) // Bits 17-23

// Bits open to manufacturers
#define STATUS_MANUFACTURER_MASK (0xFF000000U) // Bits 24-31

#endif /* TRANSDUCER_STATUS_H */