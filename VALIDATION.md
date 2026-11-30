# Acceptance checklist

Implemented and host-tested:
- Wi-Fi startup waits for the interface and retries periodically; status exposes
  disconnect reason, config/connect errors, attempts, reset cause and clock state.
- Cached default layout can render before Wi-Fi or VPN becomes available.
- HTTPS weather fetch, bounds/unit/freshness validation, calendar parsing, source
  ownership, settings persistence, read-only calendar feed and setup page.
- VPN session gate and bounded-memory map regression tests.

Hardware confirmation so far: firmware boots and renders with no Wi-Fi, correctly
reports saved access point not found. Complete end-to-end testing requires valid
current Wi-Fi and deployed/authorized Google feeds. A 24-hour wall-power test has
not yet been completed.

Required before calling an installation reliable:
1. Provision current 2.4 GHz Wi-Fi and verify an autonomous weather fetch.
2. Enable each Google feed and verify fresh agenda, account labels, recurring
   events, shared invitations, cancellations and source failure behavior.
3. Verify real agent note/custom update over VPN and LAN request rejection.
4. Cold start on the actual USB wall charger/cable at least three times; no
   computer attached. Diagnose USB power/boot hardware separately from Wi-Fi.
5. Lose/recover Wi-Fi and internet; cached screen remains useful and sources retry.
6. Observe 24 hours on wall power. Check uptime, reset cause, heap, feed success
   times, stale indications and physical screen. Do not silently reset to hide bugs.

Tests never need a personal network address in source. Device-specific evidence
belongs outside this public repository.
