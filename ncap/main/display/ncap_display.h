/**
 * @file ncap_display.h
 * @brief NCAP status screen on the CoreS3 LCD
 *
 * Shows the Thread role, the TIMs the NCAP is tracking, and recent events.
 * Sensor values are not shown. Built only when CONFIG_IEEE1451_NCAP_DISPLAY=y.
 */
#pragma once

/** Initialize the CoreS3 (power IC, LCD) and start the display task.
 *  Call once at the beginning of app_main, before the Thread stack starts. */
void ncap_display_start(void);
