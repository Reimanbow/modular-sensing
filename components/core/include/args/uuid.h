/**
 * @file uuid.h
 */
#ifndef UUID_H
#define UUID_H

#include <args/basic_types.h>

namespace IEEE1451Dot0 {
namespace Args {

static constexpr UInt8 TEDS_LENGTH_UUID = 16;

struct __attribute__((packed)) UUID {
	UInt8  geolocation[6];	// Location: latitude (24 bit), longitude (24 bit)
	UInt8  manufacturer[3];	// Manufacturer
	UInt16 year;			// Year (Gregorian calendar)
	UInt8  time[5];			// Time (milliseconds since 00:00:00 UTC on January 1)
};

struct UUIDArray {
	UInt16 length;
	UUID  *data;
};

} // namespace Args
} // namespace IEEE1451Dot0

#endif /* UUID_H */