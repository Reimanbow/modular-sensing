/**
 * @file transducer_services/dest_id.h
 * @brief Reserved destId values (UUID form) (IEEE 1451.0-2024 Annex C.6)
 *
 * destIds assigned by NcapServices have the upper 14 bytes = 0 and a sequence number in the lower 2 bytes (time[3:4]).
 *   0x0000 : broadcast (all TIMs)
 *   0x0001 : the NCAP itself
 *   0x0002-: TIMs (assigned in order by NcapServices)
 */
#ifndef IEEE1451_DEST_ID_H
#define IEEE1451_DEST_ID_H

#include <args/uuid.h>
#include <ieee1451_config.h>

namespace IEEE1451Dot0 {

/** @brief Reserved destId values (upper 14 bytes = 0, lower 2 bytes = logical number) */
static constexpr Args::UInt16 DEST_ID_BROADCAST = 0x0000U;
static constexpr Args::UInt16 DEST_ID_NCAP      = 0x0001U;
static constexpr Args::UInt16 DEST_ID_TIM_FIRST = 0x0002U;

/**
 * @brief Build a destId UUID from a UInt16 logical number
 *
 * Encoding: time[3] = high byte, time[4] = low byte, everything else 0
 */
inline Args::UUID makeDestId(Args::UInt16 id) {
    Args::UUID uuid{};
    uuid.time[3] = static_cast<Args::UInt8>(id >> 8);
    uuid.time[4] = static_cast<Args::UInt8>(id & 0xFFU);
    return uuid;
}

/** @brief Extract the UInt16 logical number from a destId UUID */
inline Args::UInt16 getDestIdNum(const Args::UUID &uuid) {
    return static_cast<Args::UInt16>(
        (static_cast<Args::UInt16>(uuid.time[3]) << 8) | uuid.time[4]);
}

/** @brief Reserved destId UUIDs
 * inline avoids ODR violations (C++17 and later) */
inline const Args::UUID DEST_UUID_BROADCAST = makeDestId(DEST_ID_BROADCAST);
inline const Args::UUID DEST_UUID_NCAP      = makeDestId(DEST_ID_NCAP);

/** @brief Registered TIM destination entry (NCAP only) */
struct DestEntry {
    bool        isActive;
    Args::UInt8 moduleId; /* Communication module (NetComm) through which the TIM is reached */
    Args::UUID  destId;
};

} // namespace IEEE1451Dot0

#endif /* IEEE1451_DEST_ID_H */