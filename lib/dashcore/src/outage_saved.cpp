#include "outage_saved.h"

#include <string.h>

#include "alerts.h"  // parseIsoUtc

namespace dash {

static bool isStatus(const OutageDay& d, const char* status) {
  return d.present && strcmp(d.status, status) == 0;
}

static bool hasDefinite(const OutageDay& d) {
  int n = d.slotCount < kSlotsMax ? d.slotCount : kSlotsMax;
  for (int i = 0; i < n; i++) {
    if (d.slots[i].type == SLOT_DEFINITE) return true;
  }
  return false;
}

bool emergencyWithoutSlots(const OutageDay& d) {
  return isStatus(d, "EmergencyShutdowns") && !hasDefinite(d);
}

static const SavedOutageDay* findSaved(const OutageSchedule& s, const char* date) {
  for (const SavedOutageDay& e : s.saved) {
    if (e.present && strcmp(e.date, date) == 0) return &e;
  }
  return nullptr;
}

static bool sameSlots(const SavedOutageDay& a, const SavedOutageDay& b) {
  return a.slotCount == b.slotCount &&
         memcmp(a.slots, b.slots, sizeof(OutageSlot) * (a.slotCount < kSlotsMax ? a.slotCount
                                                                                 : kSlotsMax)) == 0;
}

void carrySavedOutages(const OutageSchedule* prev, OutageSchedule& fresh, const char* todayDate,
                       uint32_t fetchEpoch) {
  SavedOutageDay out[kSavedDaysMax];
  memset(out, 0, sizeof(out));
  int n = 0;

  uint32_t updated = 0;
  bool updatedOk = parseIsoUtc(fresh.updatedOn, updated) && updated <= fetchEpoch;

  const OutageDay* days[2] = {&fresh.today, &fresh.tomorrow};
  for (const OutageDay* d : days) {
    if (n >= kSavedDaysMax || !isStatus(*d, "ScheduleApplies") || !d->date[0]) continue;
    SavedOutageDay& e = out[n++];
    e.present = true;
    strncpy(e.date, d->date, sizeof(e.date) - 1);
    int count = d->slotCount < kSlotsMax ? d->slotCount : kSlotsMax;
    for (int i = 0; i < count; i++) {
      if (d->slots[i].type == SLOT_DEFINITE) e.slots[e.slotCount++] = d->slots[i];
    }
    const SavedOutageDay* old = prev ? findSaved(*prev, e.date) : nullptr;
    if (updatedOk) {
      e.updatedEpoch = updated;
    } else if (old && sameSlots(*old, e)) {
      e.updatedEpoch = old->updatedEpoch;
    } else {
      e.updatedEpoch = fetchEpoch;
    }
  }

  if (prev) {
    for (const SavedOutageDay& old : prev->saved) {
      if (n >= kSavedDaysMax) break;
      if (!old.present || !old.date[0]) continue;
      if (todayDate && strcmp(old.date, todayDate) < 0) continue;  // expired
      bool covered = false;
      for (int i = 0; i < n; i++) covered |= strcmp(out[i].date, old.date) == 0;
      if (!covered) out[n++] = old;
    }
  }

  memcpy(fresh.saved, out, sizeof(out));
}

const SavedOutageDay* savedScheduleFor(const OutageSchedule& s, const OutageDay& d) {
  if (!emergencyWithoutSlots(d)) return nullptr;
  return findSaved(s, d.date);
}

}  // namespace dash
