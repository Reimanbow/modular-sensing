/**
 * @file ncap_poll.h
 * @brief NCAP sensor polling
 *
 * When a TimAnnouncement arrives, reads the TC TEDS and keeps the
 * per-channel physical quantity information as ChanInfo.
 * A polling task issues fn=1 (XdcrOperate) every 5 seconds, receives
 * the raw data and converts it to physical values using ChanInfo.
 *
 * Multiple TIMs: up to CONFIG_IEEE1451_NCAP_MAX_TIM_SLOTS are polled at the same time.
 */
#pragma once
#include <sdkconfig.h>

#include <transducer_services/ncap/ncap_services.h>
#include <args/argument.h>
#include <args/uuid.h>

/**
 * @brief Initialize the polling module.
 *        Call after ncap_task has created NcapServices.
 * @param services The created NcapServices
 */
void ncap_poll_init(IEEE1451Dot0::NcapServices *services);

/* ---- TimAnnouncement / Heartbeat / Departure callbacks ---- */
/* Registered in NcapServices::Config. */

void on_tim_announcement(IEEE1451Dot0::Args::UInt16        rcvCommId,
                         const IEEE1451Dot0::Args::UUID   *timId,
                         IEEE1451Dot0::Args::_String       timName,
                         IEEE1451Dot0::Args::UInt8         addressType,
                         const IEEE1451Dot0::Args::OctetArray *address);

void on_tim_heartbeat(IEEE1451Dot0::Args::UInt16 rcvCommId,
                      IEEE1451Dot0::Args::_String timName);

void on_tim_departure(const IEEE1451Dot0::Args::UUID *timId,
                      IEEE1451Dot0::Args::_String     timName);

