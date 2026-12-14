/**
 * @file comm.cpp
 * @brief IEEE 1451.5 Thread Comm interface adapter (9.2.1).
 */
#include "internal/context.hpp"
#include "internal/platform.hpp"

#include <ieee1451_config.h>

using namespace IEEE1451Dot0::ModuleCommunication;

static UInt16 thread_describe(UInt8 *logicalType, UInt8 *physicalType, _String *name)
{
#if CONFIG_THREAD_COMM_ROLE_NCAP
    *logicalType = 0;
#else
    *logicalType = 1;
#endif
    *physicalType = 4;
    static constexpr char NAME[] = "Thread/6LoWPAN";
    *name = _String{ sizeof(NAME) - 1, NAME };
    return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_NO_ERROR);
}

class ThreadComm : public Comm {
public:
    UInt16 init() override { return thread_comm_platform_init(); }
    UInt16 shutdown() override { return thread_comm_platform_shutdown(); }
    UInt16 sleep(TimeDuration) override {
        return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_NO_ERROR);
    }
    UInt16 wakeup() override {
        return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_NO_ERROR);
    }
    UInt16 performOperation(UInt16, TimeDuration, ArgumentArray, ArgumentArray*) override {
        return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_NO_ERROR);
    }
    UInt16 setLocalConfiguration(ArgumentArray) override {
        return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_NO_ERROR);
    }
    UInt16 getLocalConfiguration(ArgumentArray*) override {
        return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_NO_ERROR);
    }
    UInt16 sendLocalCommand(UInt8, UInt8, UInt8, ArgumentArray, OctetArray*) override {
        return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_NO_ERROR);
    }
    UInt16 describe(UInt8 *logicalType, UInt8 *physicalType, _String *name) override {
        return thread_describe(logicalType, physicalType, name);
    }
};

static ThreadComm s_comm;

void thread_comm_set_config(const thread_comm_config_t *config)
{
    g_thread_comm.config = config;
}

Comm *thread_comm_get_comm(void)
{
    return &s_comm;
}