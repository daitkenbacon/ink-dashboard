# Google Calendar feeds

These tiny hosted Apps Script applications run inside Google. No Mac, Pi, AI agent,
scheduler or inbound connection to your home is required. The display polls each
feed every five minutes. One deployment per Google account keeps personal and work
permissions separate. Alternatively authorize one account that already has access
to all desired calendars; do not change workplace sharing to circumvent policy.

## Create each feed

1. Open https://script.google.com/ under the desired Google account; create a project.
2. Paste `Code.js` into the editor. In Project Settings enable the manifest view;
   replace `appsscript.json` with the bundled manifest. Only read-only event scope
   is requested. The Calendar advanced service is declared there.
3. In the local Ink setup page's calendar section, generate a device key. Copy it
   directly into Project Settings > Script Properties as `DEVICE_KEY`. Never paste
   it into chat, the code editor, GitHub, or logs. Use a different key per account.
4. Optional Script Properties: `CALENDAR_IDS` is a JSON array of chosen calendar
   IDs, default `["primary"]`; `HIDE_TITLES=true` exposes only Busy and event times.
5. Run `authorizeCalendar` in the editor. Review and grant Google read access.
   Workplace admin policy can block authorization or external web apps; respect
   that policy and ask the administrator to approve this app if necessary.
6. Deploy > New deployment > Web app; Execute as **Me**, access **Anyone**.
   The URL is internet reachable, but event data requires the independent device
   key in a POST body. GET/invalid keys never return event data. This is not a
   publicly shared calendar or an unauthenticated event feed.
7. Paste the `/exec` deployment URL into the matching local setup section, enable
   it, and save. Repeat under the other Google account. Close setup when finished.

## Behavior and limits

- Next 12 timed, non-declined, non-cancelled, non-transparent events over seven days.
- Recurrences expanded by Google; all-day events excluded. Shared invitations are
  deduplicated by iCalUID plus occurrence start. Device merges both feeds by start.
- Private events display Busy. Account labels supplied locally appear in the strip.
- Polling sees edits/cancellations within about five minutes, then normal paper
  refresh pacing applies. No promise of instant notifications.
- Errors retain cached data; stale agenda expires after 30 minutes. A successful
  empty feed clears cancelled/absent events for that source.
- Device keys can be rotated in Script Properties and USB setup. Settings reside
  in device NVS, not firmware binaries. Physical flash extraction is possible.
- TLS is verified. Apps Script redirects to `script.googleusercontent.com`; the
  client follows only that HTTPS destination and does not forward the key.
- Google manages authorization; revoked permissions require authorization again.
  Apps Script quotas and Workspace deployment policies apply.

Changing code requires updating the deployed version. No calendar credentials,
deployment URLs, event examples from real accounts, or device keys belong in Git.

References: https://developers.google.com/apps-script/guides/web
and https://developers.google.com/apps-script/guides/content .
