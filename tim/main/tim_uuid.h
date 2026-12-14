/**
 * @file tim_uuid.h
 * @brief Load the TIM UUID from NVS / generate it from the MAC address
 */
#pragma once
#include <sdkconfig.h>
#include <args/uuid.h>

/**
 * @brief Load the TIM UUID from NVS.
 *        If none is stored, generate it from the IEEE 802.15.4 MAC address and store it in NVS.
 *        Keeps a device-specific UUID across restarts.
 * @param[out] out Where the loaded/generated UUID is written
 */
void load_or_generate_tim_uuid(IEEE1451Dot0::Args::UUID *out);

