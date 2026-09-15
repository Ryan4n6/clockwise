#pragma once
#include <stdint.h>

// When a panel that has lost wifi should give up and reboot itself, kept free of
// any Arduino header so it can be unit-tested on the host with
// `pio test -e native`. Same split as cw-textscroll: WiFiController owns the
// radio, this file owns the arithmetic.
//
// WHY THIS IS ITS OWN FILE (clockwise#10). The arithmetic lived inline in
// WiFiController::isConnected() and was wrong for months, in the direction that
// is hardest to notice: it rebooted the panel INSTANTLY on the first dropped
// poll, rather than after the five minutes its own comment promised.
//
//     if (improvSerial.isConnected()) { elapsedTimeOffline = 0; return true; }
//     if (elapsedTimeOffline == 0 && !connectionSucessfulOnce)
//       elapsedTimeOffline = millis();
//     if ((millis() - elapsedTimeOffline) > 1000 * 60 * 5) forceRestart();
//
// The success branch parks `elapsedTimeOffline` at 0. The stamp that would move
// it off 0 is guarded on `!connectionSucessfulOnce`, which is false forever after
// the first successful connect. So for any device that has been up five minutes,
// the last line reads `millis() - 0 > 5 min`, which is true, and the very first
// call after a dropped packet reboots the wall. There was no grace period at all.
//
// A reboot is not free: it lands on the boot fetch, and a boot fetch that fails
// used to show a red error splash for thirty minutes (clockwise#19). One wifi
// blip could take the panel out for half an hour.

// How long the panel tolerates being offline before restarting.
#define NET_OFFLINE_RESTART_MS (1000UL * 60 * 5)

struct NetGraceResult {
  uint32_t offlineSinceMs;   // 0 while online; when we went offline otherwise
  bool     restart;
};

// `offlineSinceMs` is the caller's stored state, 0 meaning "not currently
// offline". Feed the result back in on the next call.
//
// uint32_t throughout, deliberately. The original used a signed `long` for the
// stamp, so `millis() - elapsedTimeOffline` went negative across the millis()
// rollover at 49.7 days and the comparison stopped meaning anything. Unsigned
// subtraction wraps correctly, which is the same reason Clockface::update() uses
// it for the refetch clock.
inline NetGraceResult netGrace(bool online,
                               uint32_t nowMs,
                               uint32_t offlineSinceMs,
                               uint32_t graceMs = NET_OFFLINE_RESTART_MS)
{
  if (online) return { 0, false };

  if (offlineSinceMs == 0) {
    // First call since we dropped: start the clock HERE, unconditionally, which
    // is the whole fix. Whether we have ever been online before is a different
    // question and it is not this one's business.
    //
    // It returns `false` without doing any arithmetic, because we have been
    // offline for zero milliseconds and no grace period has elapsed. Computing
    // `nowMs - since` here instead was wrong and the tests caught it: at
    // millis() == 0 the stamp below becomes 1, and `0 - 1` in uint32_t is
    // 4294967295, which sails past any grace and reboots the panel.
    //
    // A stamp of exactly 0 would read as "not offline" on the next call, so the
    // one millisecond where millis() is 0 stamps 1 instead.
    return { nowMs == 0 ? 1 : nowMs, false };
  }

  return { offlineSinceMs, (uint32_t)(nowMs - offlineSinceMs) > graceMs };
}
