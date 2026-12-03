# Acceptance checklist

Implemented and host-tested:
- Wi-Fi startup waits for the interface and retries periodically; status exposes
  disconnect reason, config/connect errors, attempts, reset cause and clock state.
- Cached default layout can render before Wi-Fi or VPN becomes available.
- HTTPS weather fetch, bounds/unit/freshness validation, calendar parsing, source
  ownership, settings persistence, read-only calendar feed and setup page.
- VPN session gate and bounded-memory map regression tests.

Hardware confirmation so far: firmware boots and renders with no Wi-Fi, correctly
reports saved access point not found. Current Wi-Fi has since been provisioned, and repeated onboard weather fetches
have passed. Both personal and work Google feeds have passed authenticated onboard
fetching, with a work meeting selected from the combined agenda. GET and
incorrect-key requests return no calendar data from either deployment. Live
calendar edits/cancellations and the full failure matrix remain unverified.
A 24-hour wall-power test has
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

## v3.1 live checks

- Autonomous HTTPS weather fetched at startup and on two forced repeat polls.
- A temporary Wi-Fi disconnect recovered automatically, including VPN rejoin.
- Weather fetched again after network recovery; no display fault reported.
- Lowered the feed memory threshold to match measured steady-state headroom;
  deferrals now report a diagnostic instead of silently postponing updates.
- Added a USB-only Wi-Fi interruption command and host recovery regression test.

These are USB-powered hardware tests. Actual wall-supply testing and the 24-hour
soak remain separate acceptance steps. No private device
identifiers or live calendar contents are included in these results.

- A deployed personal calendar feed fetched successfully on the ESP32, with a
  meeting selected for the dashboard. No desktop calendar proxy was involved.
- Fixed setup-page save confirmation being lost when a newer USB status arrived
  before the browser poll; a regression covers accepted and rejected saves.
- The work feed is deployed and enabled alongside the personal feed. The device
  fetched a fresh work agenda and selected its meeting; state was also readable
  through the VPN from the agent host. Authentication-denial checks passed for
  both deployments. Device keys and account authorization stay out of source.
- After a software restart, both calendar URLs/keys/enabled settings persisted;
  weather and both calendars fetched successfully within the first minute. A
  transient Google error also recovered through the normal retry path before
  restart. This verifies software startup, not the separate wall-charger test.
