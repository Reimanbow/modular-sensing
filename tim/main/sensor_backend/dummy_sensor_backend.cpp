/**
 * @file dummy_sensor_backend.cpp
 * @brief Hardware-free TIM backend for communication-stack tests.
 */
#include "sensor_backend.h"

#include <esp_log.h>
#include <args/error_codes.h>

using namespace IEEE1451Dot0;
using namespace IEEE1451Dot0::Args;

static const char *TAG = "tim_dummy_backend";

class DummyTedsStore : public TedsStore {
public:
    UInt16 queryTeds(UInt8, UInt16, UInt8 *attrib, UInt8 *status,
                     UInt32 *size, UInt16 *cksum, UInt32 *maxSize) override {
        *attrib = 0x02;
        *status = 0;
        *size = 0;
        *cksum = 0;
        *maxSize = 0;
        return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::NO_ERROR);
    }

    UInt16 readTedsSegment(UInt8, UInt16, UInt32, OctetArray *block) override {
        block->length = 0;
        return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::NO_ERROR);
    }

    UInt16 writeTedsSegment(UInt8, UInt16, UInt32, OctetArray) override {
        return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::NO_ERROR);
    }
};

static DummyTedsStore g_teds_store;
static UInt8           g_channel_ids[] = {1, 2};
static _String         g_channel_names[] = {{0, nullptr}, {0, nullptr}};
static UInt8           g_dummy_bytes[] = {0xAB, 0xCD};

bool tim_sensor_backend_init(TimSensorBackendConfig *config)
{
    if (config == nullptr) return false;

    config->tedsStore = &g_teds_store;
    config->numChannels = 2;
    config->channelIds = g_channel_ids;
    config->channelNames = g_channel_names;
    ESP_LOGI(TAG, "2 fake channels registered (ch1, ch2)");
    return true;
}

UInt16 tim_sensor_read_channel(UInt8 channelId, OctetArray *dataOut)
{
    if (dataOut == nullptr) {
        return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
    }
    dataOut->data = g_dummy_bytes;
    dataOut->length = sizeof(g_dummy_bytes);
    ESP_LOGI(TAG, "ch%d -> [AB CD]", channelId);
    return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::NO_ERROR);
}

UInt16 tim_sensor_operate_channel(UInt8)
{
    return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::NO_ERROR);
}

UInt16 tim_sensor_idle_channel(UInt8)
{
    return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::NO_ERROR);
}

