/**
 * @file ncap_display.cpp
 * @brief NCAP status screen on the CoreS3 LCD (M5Unified)
 *
 * Layout (320x240, 8x16 font = 40 columns x 15 rows):
 *   row 0      title
 *   row 1      Thread role / accepting TIMs / number of TIMs
 *   row 2      "TIMs" header
 *   row 3-9    one TIM per row: name, UUID tail, state, channels, last reply
 *   row 10     "Events" header
 *   row 11-14  latest events (newest at the bottom)
 *
 * The screen is redrawn after each event and once per second (for the
 * "last reply" ages). Every row is drawn with a background color, so the
 * screen is never cleared and does not flicker.
 */
#include "ncap_display.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include <M5Unified.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <thread_comm.h>

#include "ncap_events.h"

using namespace IEEE1451Dot0::Args;

static const char *TAG = "ncap_display";

static constexpr int COLS        = 40;
static constexpr int ROW_H       = 16;
static constexpr int ROW_TITLE   = 0;
static constexpr int ROW_NET     = 1;
static constexpr int ROW_TIM_HDR = 2;
static constexpr int ROW_TIM0    = 3;
static constexpr int TIM_ROWS    = 7;
static constexpr int ROW_EVT_HDR = 10;
static constexpr int ROW_EVT0    = 11;
static constexpr int EVT_ROWS    = 4;

enum class TimState : uint8_t { Discovering, Polling, Unreachable, Failed, Departed };

struct TimRow {
    bool       used;
    UUID       timId;
    char       name[NCAP_EVENT_NAME_LEN];
    TimState   state;
    uint8_t    channels;
    TickType_t lastSeen;  /* last reply, or when the state last changed */
};

static uint8_t s_role = THREAD_COMM_DEVICE_ROLE_DISABLED;
static TimRow  s_tims[TIM_ROWS];
static char    s_events[EVT_ROWS][COLS + 1];

/* ---- helpers ---------------------------------------------------------- */

static uint32_t now_s(void)
{
    return (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS / 1000);
}

/* Last 2 bytes of the UUID as 4 hex digits (enough to tell TIMs apart). */
static void uuid_tail(const UUID &id, char out[5])
{
    const uint8_t *b = reinterpret_cast<const uint8_t *>(&id);
    snprintf(out, 5, "%02x%02x", b[sizeof(UUID) - 2], b[sizeof(UUID) - 1]);
}

static void draw_row(int row, uint16_t fg, const char *fmt, ...)
{
    char buf[COLS + 1];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n < 0) n = 0;
    if (n > COLS) n = COLS;
    memset(buf + n, ' ', COLS - n);  /* pad so the old text is overwritten */
    buf[COLS] = '\0';
    M5.Display.setTextColor(fg, TFT_BLACK);
    M5.Display.drawString(buf, 0, row * ROW_H);
}

static const char *role_label(uint8_t role)
{
    switch (role) {
    case THREAD_COMM_DEVICE_ROLE_DETACHED: return "searching";
    case THREAD_COMM_DEVICE_ROLE_CHILD:    return "child";
    case THREAD_COMM_DEVICE_ROLE_ROUTER:   return "router";
    case THREAD_COMM_DEVICE_ROLE_LEADER:   return "leader";
    default:                               return "starting";
    }
}

static TimRow *find_or_add(const UUID &id)
{
    TimRow *reuse = nullptr;
    for (auto &t : s_tims) {
        if (t.used && memcmp(&t.timId, &id, sizeof(UUID)) == 0) return &t;
        if (!t.used && reuse == nullptr) reuse = &t;
    }
    if (reuse == nullptr) {
        /* Table full: reuse a row of a TIM that is gone. */
        for (auto &t : s_tims) {
            if (t.state == TimState::Departed || t.state == TimState::Unreachable ||
                t.state == TimState::Failed) { reuse = &t; break; }
        }
    }
    if (reuse != nullptr) {
        memset(reuse, 0, sizeof(*reuse));
        reuse->used = true;
        memcpy(&reuse->timId, &id, sizeof(UUID));
    }
    return reuse;
}

static void add_event(const char *fmt, ...)
{
    for (int i = 0; i < EVT_ROWS - 1; ++i) {
        memcpy(s_events[i], s_events[i + 1], sizeof(s_events[i]));
    }
    uint32_t t = now_s();
    int n = snprintf(s_events[EVT_ROWS - 1], sizeof(s_events[0]), "%02u:%02u ",
                     (unsigned)((t / 60) % 100), (unsigned)(t % 60));
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(s_events[EVT_ROWS - 1] + n, sizeof(s_events[0]) - n, fmt, ap);
    va_end(ap);
}

/* ---- event handling ---------------------------------------------------- */

static void apply_event(const NcapEvent &ev)
{
    if (ev.type == NcapEventType::NetworkRole) {
        s_role = ev.value;
        add_event("Thread %s", role_label(s_role));
        return;
    }

    char tail[5];
    uuid_tail(ev.timId, tail);
    TimRow *t = find_or_add(ev.timId);
    if (t != nullptr && ev.name[0] != '\0') {
        memcpy(t->name, ev.name, sizeof(t->name));
    }
    const char *name = (t != nullptr && t->name[0] != '\0') ? t->name : "TIM";
    const TickType_t now = xTaskGetTickCount();

    switch (ev.type) {
    case NcapEventType::TimAnnounced:
        if (t) { t->state = TimState::Discovering; t->lastSeen = now; }
        add_event("%s %s announced", name, tail);
        break;
    case NcapEventType::TimRestarted:
        if (t) { t->state = TimState::Discovering; t->lastSeen = now; }
        add_event("%s %s restarted", name, tail);
        break;
    case NcapEventType::TimRecovering:
        if (t) { t->state = TimState::Discovering; t->lastSeen = now; }
        add_event("%s %s recovering", name, tail);
        break;
    case NcapEventType::TimDiscoveryFailed:
        if (t) { t->state = TimState::Failed; t->lastSeen = now; }
        add_event("%s %s discovery failed", name, tail);
        break;
    case NcapEventType::TimPolling:
        if (t) { t->state = TimState::Polling; t->channels = ev.value; t->lastSeen = now; }
        add_event("%s %s polling %uch", name, tail, (unsigned)ev.value);
        break;
    case NcapEventType::TimSeen:
        if (t) { t->state = TimState::Polling; t->lastSeen = now; }
        break;
    case NcapEventType::TimUnreachable:
        if (t) { t->state = TimState::Unreachable; t->lastSeen = now; }
        add_event("%s %s unreachable", name, tail);
        break;
    case NcapEventType::TimDeparted:
        if (t) { t->state = TimState::Departed; t->lastSeen = now; }
        add_event("%s %s departed", name, tail);
        break;
    default:
        break;
    }
}

/* ---- drawing ----------------------------------------------------------- */

static void redraw(void)
{
    int active = 0;
    for (auto &t : s_tims) {
        if (t.used && (t.state == TimState::Discovering || t.state == TimState::Polling)) ++active;
    }

    M5.Display.startWrite();

    draw_row(ROW_TITLE, TFT_WHITE, "IEEE 1451.0 NCAP");
    const bool accepting = s_role == THREAD_COMM_DEVICE_ROLE_LEADER ||
                           s_role == THREAD_COMM_DEVICE_ROLE_ROUTER;
    draw_row(ROW_NET, accepting ? TFT_GREEN : TFT_YELLOW, "Thread: %-9s %s  TIMs: %d",
             role_label(s_role), accepting ? "accepting" : "         ", active);

    draw_row(ROW_TIM_HDR, TFT_DARKGREY, "-- TIMs ---------------------------------");
    const TickType_t now = xTaskGetTickCount();
    for (int i = 0; i < TIM_ROWS; ++i) {
        const TimRow &t = s_tims[i];
        if (!t.used) {
            draw_row(ROW_TIM0 + i, TFT_DARKGREY, "");
            continue;
        }
        const char *label;
        uint16_t    color;
        switch (t.state) {
        case TimState::Discovering: label = "SETUP";   color = TFT_YELLOW;   break;
        case TimState::Polling:     label = "OK";      color = TFT_GREEN;    break;
        case TimState::Unreachable: label = "LOST";    color = TFT_RED;      break;
        case TimState::Failed:      label = "FAILED";  color = TFT_RED;      break;
        default:                    label = "GONE";    color = TFT_DARKGREY; break;
        }
        char tail[5];
        uuid_tail(t.timId, tail);
        uint32_t age = (uint32_t)((now - t.lastSeen) * portTICK_PERIOD_MS / 1000);
        char age_str[8];
        if (age < 60)        snprintf(age_str, sizeof(age_str), "%us", (unsigned)age);
        else if (age < 6000) snprintf(age_str, sizeof(age_str), "%um", (unsigned)(age / 60));
        else                 snprintf(age_str, sizeof(age_str), ">99m");
        draw_row(ROW_TIM0 + i, color, "%-12.12s %s %-6s %2uch %5s",
                 t.name[0] ? t.name : "?", tail, label, (unsigned)t.channels, age_str);
    }

    draw_row(ROW_EVT_HDR, TFT_DARKGREY, "-- Events -------------------------------");
    for (int i = 0; i < EVT_ROWS; ++i) {
        draw_row(ROW_EVT0 + i, TFT_CYAN, "%s", s_events[i]);
    }

    M5.Display.endWrite();
}

static void display_task(void *arg)
{
    (void)arg;
    while (true) {
        NcapEvent ev;
        /* Wake at least once per second to refresh the "last reply" ages. */
        if (ncap_event_receive(&ev, pdMS_TO_TICKS(1000))) {
            apply_event(ev);
            while (ncap_event_receive(&ev, 0)) {
                apply_event(ev);
            }
        }
        redraw();
    }
}

void ncap_display_start(void)
{
    auto cfg = M5.config();
    cfg.internal_mic = false;  /* audio is not used */
    cfg.internal_spk = false;
    M5.begin(cfg);
    M5.Display.fillScreen(TFT_BLACK);
    M5.Display.setFont(&fonts::AsciiFont8x16);

    ncap_events_init();
    redraw();

    if (xTaskCreate(display_task, "ncap_display", 4096, nullptr, 2, nullptr) != pdPASS) {
        ESP_LOGE(TAG, "failed to start display task");
    }
}
