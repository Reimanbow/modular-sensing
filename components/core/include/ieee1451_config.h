/**
 * @file ieee1451_config.h
 * @brief IEEE 1451.0 core library configuration
 *
 * Each value can be overridden with a compile definition.
 */
#ifndef IEEE1451_CONFIG_H
#define IEEE1451_CONFIG_H

/** Maximum number of communication modules registered at once */
#ifndef IEEE1451_MAX_COMM_MODULES
#define IEEE1451_MAX_COMM_MODULES 4
#endif

/** Maximum number of TransducerChannels (8 ports of a TCA9548A) */
#ifndef IEEE1451_MAX_TRANSDUCER_CHANNELS
#define IEEE1451_MAX_TRANSDUCER_CHANNELS 8
#endif

/** Maximum number of TIM destinations managed by an NCAP */
#ifndef IEEE1451_MAX_DESTINATIONS
#define IEEE1451_MAX_DESTINATIONS 32
#endif

/** Maximum TEDS length in bytes */
#ifndef IEEE1451_MAX_TEDS_SIZE
#define IEEE1451_MAX_TEDS_SIZE 1024
#endif

/** Maximum message payload size in bytes */
#ifndef IEEE1451_MAX_PAYLOAD_SIZE
#define IEEE1451_MAX_PAYLOAD_SIZE 512
#endif

/** Maximum number of Arguments per ArgumentArray */
#ifndef IEEE1451_MAX_ARGS
#define IEEE1451_MAX_ARGS 32
#endif

#endif /* IEEE1451_CONFIG_H */
