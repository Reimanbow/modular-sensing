# Implemented scope of IEEE 1451.0

English | [日本語](ieee1451_scope.ja.md)

This implementation is limited to the parts of IEEE 1451.0-2024 needed to read sensor values on command from the NCAP. It does not implement the whole standard.

## Operating modes

- TEDS are static. They do not change while running.
- Sampling is Immediate only (measure when a command is received).
- Data is sent only when commanded (no unsolicited transmission or streaming).
- No buffering (one sample per command).
- Sensor modules are recognized only when the TIM starts (cold plug).

## Commands accepted by the TIM

For commands not listed here, the TIM returns CommandRejected (ILLEGAL_MODE).

CommonCmd (class 1):

- fn=1 Query TEDS
- fn=2 Read TEDS segment
- fn=3 Write TEDS segment — accepted, but always returns an error because the TEDS are read-only
- fn=4 Update TEDS — returns the same information as fn=1
- fn=5 Run self-test — no self-test is provided, so it returns an error
- fn=6–12 status related (SRMask, status-event / status-condition registers, SEProtocol read/write)
- fn=13 TIM discovery
- fn=14 Transducer discovery

XdcrOperate (class 3):

- fn=1 Read TransducerChannel data-set segment

XdcrEither (class 4):

- fn=1 TransducerChannel Operate
- fn=2 TransducerChannel Idle
- fn=4 Read trigger state
- fn=7 Read AddressGroup assignment

TIMActive (class 6):

- fn=1 Read TIM version
- fn=3 / fn=4 Store / Recall operational setup — no storage is provided, so they return an error
- fn=5 Read IEEE 1451.0 version
- fn=6 / fn=7 Transducer event notification / Set event threshold — accepted, but do nothing

AnyState (class 7):

- fn=1 Reset — resets the channel state (does not restart the TIM)

## Notifications from the TIM to the NCAP

- TimAnnouncement (AnyState fn=2): sent at startup. Resent every 30 seconds until the first command arrives from the NCAP.
- TimHeartbeat (AnyState fn=3): sent every 30 seconds.

TimDeparture, TransducerAnnouncement and TransducerDeparture are not sent.

## TEDS

The EEPROM of a sensor module holds the following TEDS for each channel ([eeprom_layout.md](eeprom_layout.md)):

- TransducerChannel TEDS (access code 3)
- Calibration TEDS (access code 5): linear correction (LinOnly) only
- End-Users' Application-Specific TEDS (access code 7): container for the sensor script

Deviation from the standard:

- In the End-Users' Application-Specific TEDS only, field lengths are 2 bytes.

TIM-wide TEDS (channel 0) are not provided.

- Meta TEDS, PHY TEDS: none
- User's Transducer Name TEDS: none. The TIM name is fixed to "WTIM", and TIMs are distinguished by UUID

## NCAP

The NCAP manages TIMs with the following of the commands above:

- TIM discovery: on a TimAnnouncement, examine the TIM and its channels with fn=13 and fn=14
- TEDS reading: read the TransducerChannel TEDS and Calibration TEDS with fn=2
- Measurement: switch to Operating with XdcrEither fn=1, then read every 5 seconds with XdcrOperate fn=1

When the NCAP's automatic processing (auto polling in menuconfig) is turned off, only the NCAP services and receive handling remain. Use this when writing your own processing.

## Communication

The IEEE 1451.0 communication module interface is implemented over UDP (port 1451) on Thread (OpenThread).

## Required for conformance but not implemented

Clause 1.4 (Conformance) of IEEE 1451.0-2024 defines the conditions for a TIM, an NCAP and an APP to be considered conformant. This implementation does not meet the following of them, so it is not a conformant implementation of the standard.

TIM:

- Required TEDS: Meta TEDS (1), User's Transducer Name TEDS (12), PHY TEDS (13)
- Required commands
  - CommonCmd fn=3 Write TEDS segment, fn=5 Run self-test (accepted, but always return an error)
  - XdcrIdle fn=3 AddressGroup definition
  - XdcrOperate fn=3 Trigger
  - TIMActive fn=3 / fn=4 Store / Recall operational setup (accepted, but always return an error)
  - TIMActive fn=6 / fn=7 Event Notification / Set transducer event threshold (accepted, but do nothing)
  - AnyState fn=4 TIMDeparture, fn=5 TransducerAnnouncement, fn=6 TransducerDeparture (not sent)
- UUID (Clause 7): the format follows the structure in Clause 7, but the content is made from the MAC address, not from location and time
- Security (Clause 8): none (including the Security TEDS)
- Time synchronization (Clause 9): none (including the Time Synchronous TEDS)
- Communication: communication with the NCAP is a custom implementation over UDP on Thread, not a method defined by another standard of the IEEE 1451 family (such as IEEE 1451.5)

NCAP:

- Security (Clause 8), time synchronization (Clause 9): none
- Network services (Clause 10): none. There is no interface to an APP
- Communication method with an APP (such as IEEE P1451.1.6): none

APP: not implemented.
