#include "unity.h"
#include <NetGrace.h>

void setUp(void) {}
void tearDown(void) {}

static const uint32_t MIN = 60000UL;

void test_online_clears_the_clock(void) {
  NetGraceResult r = netGrace(true, 900000UL, 123456UL);
  TEST_ASSERT_EQUAL_UINT32(0, r.offlineSinceMs);
  TEST_ASSERT_FALSE(r.restart);
}

void test_going_offline_starts_the_clock_now(void) {
  NetGraceResult r = netGrace(false, 700000UL, 0);
  TEST_ASSERT_EQUAL_UINT32(700000UL, r.offlineSinceMs);
  TEST_ASSERT_FALSE(r.restart);
}

void test_staying_offline_keeps_the_original_stamp(void) {
  uint32_t since = 0;
  for (uint32_t t = 700000UL; t < 700000UL + 4 * MIN; t += 10000UL) {
    NetGraceResult r = netGrace(false, t, since);
    since = r.offlineSinceMs;
    TEST_ASSERT_EQUAL_UINT32(700000UL, since);
    TEST_ASSERT_FALSE(r.restart);
  }
}

void test_restart_only_after_the_grace_elapses(void) {
  const uint32_t since = 700000UL;
  TEST_ASSERT_FALSE(netGrace(false, since + 5 * MIN, since).restart);
  TEST_ASSERT_TRUE(netGrace(false, since + 5 * MIN + 1, since).restart);
}

// THE REGRESSION (clockwise#10). This is the exact shape the old code produced:
// a device that has been up a while, that has connected successfully before, and
// that has just missed ONE poll. The success branch had parked the stamp at 0 and
// the guard stopped anything moving it, so `millis() - 0` was the whole uptime and
// the panel rebooted on the spot. No grace period, on a wall clock.
void test_a_single_dropped_poll_after_long_uptime_does_not_restart(void) {
  for (uint32_t uptime = 5 * MIN; uptime <= 600 * MIN; uptime += 37 * MIN) {
    NetGraceResult r = netGrace(false, uptime, 0);
    TEST_ASSERT_FALSE_MESSAGE(r.restart, "rebooted on the first dropped poll");
    TEST_ASSERT_EQUAL_UINT32(uptime, r.offlineSinceMs);
  }
}

// And the other half: having gone offline, it still gets there eventually.
void test_a_real_outage_still_restarts(void) {
  uint32_t since = 0;
  bool restarted = false;
  for (uint32_t t = 900000UL; t <= 900000UL + 10 * MIN; t += 30000UL) {
    NetGraceResult r = netGrace(false, t, since);
    since = r.offlineSinceMs;
    if (r.restart) { restarted = true; break; }
  }
  TEST_ASSERT_TRUE_MESSAGE(restarted, "a ten minute outage never restarted");
}

// Coming back before the grace runs out clears the clock, so the next blip gets
// its own full five minutes rather than inheriting the last one's.
void test_recovering_resets_the_grace(void) {
  NetGraceResult r = netGrace(false, 100000UL, 0);
  r = netGrace(false, 100000UL + 4 * MIN, r.offlineSinceMs);
  TEST_ASSERT_FALSE(r.restart);

  r = netGrace(true, 100000UL + 4 * MIN + 1000, r.offlineSinceMs);
  TEST_ASSERT_EQUAL_UINT32(0, r.offlineSinceMs);

  // Drops again one second later. Four minutes of the previous outage must not
  // carry over.
  r = netGrace(false, 100000UL + 4 * MIN + 2000, r.offlineSinceMs);
  TEST_ASSERT_FALSE(r.restart);
}

// millis() wraps at 49.7 days. The original stored the stamp in a signed `long`,
// so the subtraction went negative across the wrap and the comparison stopped
// meaning anything. Unsigned wraps correctly.
void test_millis_rollover(void) {
  const uint32_t since = 0xFFFFFF00UL;          // moments before the wrap
  const uint32_t now   = 0x00000100UL;          // just after it

  NetGraceResult r = netGrace(false, now, since);
  TEST_ASSERT_EQUAL_UINT32(since, r.offlineSinceMs);
  TEST_ASSERT_FALSE_MESSAGE(r.restart, "the rollover was read as a long outage");

  TEST_ASSERT_TRUE(netGrace(false, since + 5 * MIN + 1, since).restart);
}

void test_a_zero_stamp_is_never_stored(void) {
  // 0 is the caller's "not offline" sentinel, so it must not also be a valid
  // stamp, or the very next call would think we had come back.
  NetGraceResult r = netGrace(false, 0, 0);
  TEST_ASSERT_NOT_EQUAL_UINT32(0, r.offlineSinceMs);
  TEST_ASSERT_FALSE(r.restart);
}

int runUnityTests(void) {
  UNITY_BEGIN();
  RUN_TEST(test_online_clears_the_clock);
  RUN_TEST(test_going_offline_starts_the_clock_now);
  RUN_TEST(test_staying_offline_keeps_the_original_stamp);
  RUN_TEST(test_restart_only_after_the_grace_elapses);
  RUN_TEST(test_a_single_dropped_poll_after_long_uptime_does_not_restart);
  RUN_TEST(test_a_real_outage_still_restarts);
  RUN_TEST(test_recovering_resets_the_grace);
  RUN_TEST(test_millis_rollover);
  RUN_TEST(test_a_zero_stamp_is_never_stored);
  return UNITY_END();
}

int main() { runUnityTests(); }
