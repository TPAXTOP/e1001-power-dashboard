// Host-side unit tests for the saved outage schedule (outage_saved.h) and
// its status-bar text during emergencies (pio test -e native).
#include <string.h>

#include <outage_saved.h>
#include <status.h>
#include <unity.h>

using namespace dash;

void setUp() {}
void tearDown() {}

// NotPlanned / Definite a-b / NotPlanned, like Yasno sends a published day.
static void makeDay(OutageDay& d, const char* date, const char* status, int a, int b) {
  memset(&d, 0, sizeof(d));
  d.present = true;
  strcpy(d.date, date);
  strcpy(d.status, status);
  d.slotCount = 3;
  d.slots[0] = {0, (uint16_t)a, SLOT_NOT_PLANNED};
  d.slots[1] = {(uint16_t)a, (uint16_t)b, SLOT_DEFINITE};
  d.slots[2] = {(uint16_t)b, 1440, SLOT_NOT_PLANNED};
}

static void makeEmergency(OutageDay& d, const char* date) {
  memset(&d, 0, sizeof(d));
  d.present = true;
  strcpy(d.date, date);
  strcpy(d.status, "EmergencyShutdowns");
}

static const uint32_t kFetch = 1762351200;  // 2025-11-05T14:00:00Z

static void test_applies_days_are_saved() {
  OutageSchedule s;
  memset(&s, 0, sizeof(s));
  makeDay(s.today, "2025-11-05", "ScheduleApplies", 1080, 1290);
  makeDay(s.tomorrow, "2025-11-06", "WaitingForSchedule", 0, 60);
  strcpy(s.updatedOn, "2025-11-05T12:30:00+00:00");

  carrySavedOutages(nullptr, s, "2025-11-05", kFetch);
  TEST_ASSERT_TRUE(s.saved[0].present);
  TEST_ASSERT_EQUAL_STRING("2025-11-05", s.saved[0].date);
  TEST_ASSERT_EQUAL(1, s.saved[0].slotCount);  // Definite only
  TEST_ASSERT_EQUAL(1080, s.saved[0].slots[0].startMin);
  TEST_ASSERT_EQUAL(1290, s.saved[0].slots[0].endMin);
  TEST_ASSERT_EQUAL_UINT32(kFetch - 5400, s.saved[0].updatedEpoch);
  TEST_ASSERT_FALSE(s.saved[1].present);  // tomorrow is not published
}

static void test_emergency_keeps_previous_copy() {
  OutageSchedule prev;
  memset(&prev, 0, sizeof(prev));
  makeDay(prev.today, "2025-11-05", "ScheduleApplies", 1080, 1290);
  strcpy(prev.updatedOn, "2025-11-05T12:30:00Z");
  carrySavedOutages(nullptr, prev, "2025-11-05", kFetch);

  OutageSchedule fresh;
  memset(&fresh, 0, sizeof(fresh));
  makeEmergency(fresh.today, "2025-11-05");
  strcpy(fresh.updatedOn, "2025-11-05T15:00:00Z");
  carrySavedOutages(&prev, fresh, "2025-11-05", kFetch + 3600);

  TEST_ASSERT_TRUE(fresh.saved[0].present);
  TEST_ASSERT_EQUAL_STRING("2025-11-05", fresh.saved[0].date);
  TEST_ASSERT_EQUAL(1080, fresh.saved[0].slots[0].startMin);
  TEST_ASSERT_EQUAL_UINT32(prev.saved[0].updatedEpoch, fresh.saved[0].updatedEpoch);

  const SavedOutageDay* shown = savedScheduleFor(fresh, fresh.today);
  TEST_ASSERT_NOT_NULL(shown);
  TEST_ASSERT_EQUAL_PTR(&fresh.saved[0], shown);
}

static void test_newer_publication_replaces_copy() {
  OutageSchedule prev;
  memset(&prev, 0, sizeof(prev));
  makeDay(prev.today, "2025-11-05", "ScheduleApplies", 1080, 1290);
  carrySavedOutages(nullptr, prev, "2025-11-05", kFetch);

  OutageSchedule fresh;
  memset(&fresh, 0, sizeof(fresh));
  makeDay(fresh.today, "2025-11-05", "ScheduleApplies", 600, 780);
  carrySavedOutages(&prev, fresh, "2025-11-05", kFetch + 600);
  TEST_ASSERT_EQUAL(600, fresh.saved[0].slots[0].startMin);
  TEST_ASSERT_FALSE(fresh.saved[1].present);  // no duplicate of the same date
}

static void test_expired_dates_dropped() {
  OutageSchedule prev;
  memset(&prev, 0, sizeof(prev));
  makeDay(prev.today, "2025-11-04", "ScheduleApplies", 60, 120);
  makeDay(prev.tomorrow, "2025-11-05", "ScheduleApplies", 1080, 1290);
  carrySavedOutages(nullptr, prev, "2025-11-04", kFetch);
  TEST_ASSERT_TRUE(prev.saved[1].present);

  OutageSchedule fresh;
  memset(&fresh, 0, sizeof(fresh));
  makeEmergency(fresh.today, "2025-11-05");
  carrySavedOutages(&prev, fresh, "2025-11-05", kFetch + 86400);
  TEST_ASSERT_TRUE(fresh.saved[0].present);
  TEST_ASSERT_EQUAL_STRING("2025-11-05", fresh.saved[0].date);
  TEST_ASSERT_FALSE(fresh.saved[1].present);  // 2025-11-04 expired
}

static void test_updated_epoch_fallback() {
  OutageSchedule prev;
  memset(&prev, 0, sizeof(prev));
  makeDay(prev.today, "2025-11-05", "ScheduleApplies", 1080, 1290);
  carrySavedOutages(nullptr, prev, "2025-11-05", kFetch);  // no updatedOn
  TEST_ASSERT_EQUAL_UINT32(kFetch, prev.saved[0].updatedEpoch);

  // same slots, still no usable updatedOn: the first sighting stays
  OutageSchedule fresh;
  memset(&fresh, 0, sizeof(fresh));
  makeDay(fresh.today, "2025-11-05", "ScheduleApplies", 1080, 1290);
  strcpy(fresh.updatedOn, "2025-11-06T00:00:00Z");  // in the future: ignored
  carrySavedOutages(&prev, fresh, "2025-11-05", kFetch + 600);
  TEST_ASSERT_EQUAL_UINT32(kFetch, fresh.saved[0].updatedEpoch);

  // changed slots: stamped with this fetch
  OutageSchedule changed;
  memset(&changed, 0, sizeof(changed));
  makeDay(changed.today, "2025-11-05", "ScheduleApplies", 600, 780);
  carrySavedOutages(&fresh, changed, "2025-11-05", kFetch + 1200);
  TEST_ASSERT_EQUAL_UINT32(kFetch + 1200, changed.saved[0].updatedEpoch);
}

static void test_saved_schedule_for_conditions() {
  OutageSchedule s;
  memset(&s, 0, sizeof(s));
  makeDay(s.today, "2025-11-05", "ScheduleApplies", 1080, 1290);
  carrySavedOutages(nullptr, s, "2025-11-05", kFetch);

  // the schedule applies: nothing to substitute
  TEST_ASSERT_NULL(savedScheduleFor(s, s.today));

  // emergency with only a NotPlanned slot counts as "no slots"
  makeEmergency(s.today, "2025-11-05");
  s.today.slotCount = 1;
  s.today.slots[0] = {0, 1440, SLOT_NOT_PLANNED};
  TEST_ASSERT_TRUE(emergencyWithoutSlots(s.today));
  TEST_ASSERT_NOT_NULL(savedScheduleFor(s, s.today));

  // emergency with live Definite slots: those are shown
  makeDay(s.today, "2025-11-05", "EmergencyShutdowns", 600, 720);
  TEST_ASSERT_FALSE(emergencyWithoutSlots(s.today));
  TEST_ASSERT_NULL(savedScheduleFor(s, s.today));

  // another date
  makeEmergency(s.tomorrow, "2025-11-06");
  TEST_ASSERT_NULL(savedScheduleFor(s, s.tomorrow));

  // not present
  OutageDay none;
  memset(&none, 0, sizeof(none));
  TEST_ASSERT_NULL(savedScheduleFor(s, none));
}

// --- status bar (status.h) -----------------------------------------------------

static void emergencyWithSaved(OutageSchedule& s, int a, int b) {
  memset(&s, 0, sizeof(s));
  makeDay(s.today, "2025-11-05", "ScheduleApplies", a, b);
  carrySavedOutages(nullptr, s, "2025-11-05", kFetch);
  makeEmergency(s.today, "2025-11-05");
}

static void test_status_emergency_with_saved() {
  OutageSchedule s;
  char buf[128];
  emergencyWithSaved(s, 1080, 1290);  // 18:00-21:30

  TEST_ASSERT_TRUE(formatOutageStatus(s, 16 * 60, buf, sizeof(buf)));
  TEST_ASSERT_EQUAL_STRING("Emergency outages \xC2\xB7 by schedule: next off 18:00-21:30", buf);

  TEST_ASSERT_TRUE(formatOutageStatus(s, 19 * 60, buf, sizeof(buf)));
  TEST_ASSERT_EQUAL_STRING("Emergency outages \xC2\xB7 by schedule: off until 21:30", buf);

  TEST_ASSERT_TRUE(formatOutageStatus(s, 22 * 60, buf, sizeof(buf)));
  TEST_ASSERT_EQUAL_STRING("Emergency outages \xC2\xB7 by schedule: power on", buf);

  // tomorrow's confirmed outage after today's saved ones
  makeDay(s.tomorrow, "2025-11-06", "ScheduleApplies", 120, 330);
  TEST_ASSERT_TRUE(formatOutageStatus(s, 22 * 60, buf, sizeof(buf)));
  TEST_ASSERT_EQUAL_STRING("Emergency outages \xC2\xB7 by schedule: next off tomorrow 02:00-05:30",
                           buf);
}

static void test_status_emergency_across_midnight() {
  OutageSchedule s;
  char buf[128];
  emergencyWithSaved(s, 1320, 1440);  // 22:00-24:00
  makeDay(s.tomorrow, "2025-11-06", "ScheduleApplies", 0, 150);
  TEST_ASSERT_TRUE(formatOutageStatus(s, 23 * 60, buf, sizeof(buf)));
  TEST_ASSERT_EQUAL_STRING("Emergency outages \xC2\xB7 by schedule: off until tomorrow 02:30", buf);
}

static void test_status_emergency_without_saved() {
  OutageSchedule s;
  memset(&s, 0, sizeof(s));
  makeEmergency(s.today, "2025-11-05");
  char buf[128];
  TEST_ASSERT_TRUE(formatOutageStatus(s, 600, buf, sizeof(buf)));
  TEST_ASSERT_EQUAL_STRING("Emergency outages, schedule suspended", buf);
}

static void test_status_saved_tomorrow_not_stated() {
  // Today applies, tomorrow is an emergency with a saved copy: the normal
  // countdown only states confirmed outages.
  OutageSchedule s;
  memset(&s, 0, sizeof(s));
  makeDay(s.today, "2025-11-05", "ScheduleApplies", 60, 120);
  makeDay(s.tomorrow, "2025-11-06", "ScheduleApplies", 480, 690);
  carrySavedOutages(nullptr, s, "2025-11-05", kFetch);
  makeEmergency(s.tomorrow, "2025-11-06");
  TEST_ASSERT_NOT_NULL(savedScheduleFor(s, s.tomorrow));
  char buf[128];
  TEST_ASSERT_FALSE(formatOutageStatus(s, 22 * 60, buf, sizeof(buf)));
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_applies_days_are_saved);
  RUN_TEST(test_emergency_keeps_previous_copy);
  RUN_TEST(test_newer_publication_replaces_copy);
  RUN_TEST(test_expired_dates_dropped);
  RUN_TEST(test_updated_epoch_fallback);
  RUN_TEST(test_saved_schedule_for_conditions);
  RUN_TEST(test_status_emergency_with_saved);
  RUN_TEST(test_status_emergency_across_midnight);
  RUN_TEST(test_status_emergency_without_saved);
  RUN_TEST(test_status_saved_tomorrow_not_stated);
  return UNITY_END();
}
