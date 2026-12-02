// The last published outage schedule per date, shown during emergency
// outages. Yasno replaces a day's schedule with "EmergencyShutdowns", usually
// without slots, when the planned schedule is suspended; the planned hours
// are still the best guess of when power goes off. Firmware-only (the web
// dashboard has no such fallback; the power-outages app does), so there is
// no parity constraint. Pure C++, host-unit-tested.
#pragma once

#include <stdint.h>

#include "data_model.h"

namespace dash {

// Fills fresh.saved[] after a successful fetch:
// - every present fresh day whose status is "ScheduleApplies" is saved (its
//   Definite slots), stamped with fresh.updatedOn, or - when that does not
//   parse or lies after fetchEpoch - with the previous entry's stamp if the
//   slots did not change, else fetchEpoch;
// - entries of prev (the cached schedule of the same group; nullptr = none)
//   for other dates are carried over, unless they are older than todayDate
//   ("YYYY-MM-DD", local). An emergency day therefore never replaces a saved
//   copy, and yesterday's copy expires by itself.
void carrySavedOutages(const OutageSchedule* prev, OutageSchedule& fresh, const char* todayDate,
                       uint32_t fetchEpoch);

// The saved schedule to show for day d of s: only for a present
// "EmergencyShutdowns" day without any Definite slot, and only a copy of
// the same date. nullptr otherwise.
const SavedOutageDay* savedScheduleFor(const OutageSchedule& s, const OutageDay& d);

// "EmergencyShutdowns" day without any Definite slot (none, or only
// NotPlanned ones): nothing on it says when power goes off.
bool emergencyWithoutSlots(const OutageDay& d);

}  // namespace dash
