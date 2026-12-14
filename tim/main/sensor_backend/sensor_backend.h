/**
 * @file sensor_backend.h
 * @brief Sensor/TEDS backend boundary used by the TIM application.
 */
#pragma once

#include <args/argument.h>
#include <args/basic_types.h>
#include <transducer_services/tim/teds_store.h>

struct TimSensorBackendConfig {
    IEEE1451Dot0::TedsStore             *tedsStore;
    IEEE1451Dot0::Args::UInt8            numChannels;
    IEEE1451Dot0::Args::UInt8           *channelIds;
    IEEE1451Dot0::Args::_String         *channelNames;
};

/** Initialize the selected backend and return its TimServices configuration. */
bool tim_sensor_backend_init(TimSensorBackendConfig *config);

/** TimServices readChannel callback implemented by the selected backend. */
IEEE1451Dot0::Args::UInt16 tim_sensor_read_channel(
    IEEE1451Dot0::Args::UInt8 channelId,
    IEEE1451Dot0::Args::OctetArray *dataOut);
IEEE1451Dot0::Args::UInt16 tim_sensor_operate_channel(IEEE1451Dot0::Args::UInt8 channelId);
IEEE1451Dot0::Args::UInt16 tim_sensor_idle_channel(IEEE1451Dot0::Args::UInt8 channelId);

