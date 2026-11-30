/* Deploy one copy per Google account. Never put account IDs or keys in source. */
function ascii(value, length) {
  return String(value || '').normalize('NFKD').replace(/[^\x20-\x7e]/g, ' ').replace(/\s+/g, ' ').trim().slice(0, length);
}
function safeEqual(a, b) {
  if (typeof a !== 'string' || typeof b !== 'string' || a.length < 32 || a.length > 95 || b.length !== a.length) return false;
  let diff = 0;
  for (let i = 0; i < a.length; i++) diff |= a.charCodeAt(i) ^ b.charCodeAt(i);
  return diff === 0;
}
function compactEvents(events, now, hideTitles) {
  const byId = new Map();
  for (const e of events) {
    if (e.status === 'cancelled' || !e.start?.dateTime || !e.end?.dateTime || e.transparency === 'transparent') continue;
    if ((e.attendees || []).some(a => a.self && a.responseStatus === 'declined')) continue;
    const start = Math.floor(Date.parse(e.start.dateTime) / 1000), end = Math.floor(Date.parse(e.end.dateTime) / 1000);
    if (!Number.isFinite(start) || !Number.isFinite(end) || end <= now || end <= start || end - start > 86400) continue;
    const identity = (e.iCalUID || e.id) + ':' + start;
    const id = Utilities.computeDigest(Utilities.DigestAlgorithm.SHA_256, identity).slice(0, 16).map(x => ((x + 256) % 256).toString(16).padStart(2, '0')).join('');
    const privateEvent = hideTitles || e.visibility === 'private';
    const item = {id, title: privateEvent ? 'Busy' : ascii(e.summary || 'Untitled event', 64), location: privateEvent ? '' : ascii(e.location, 32), start, end};
    if (!byId.has(id)) byId.set(id, item);
  }
  return [...byId.values()].sort((a, b) => a.start - b.start || a.id.localeCompare(b.id)).slice(0, 12);
}
function makeFeed() {
  const props = PropertiesService.getScriptProperties();
  const ids = JSON.parse(props.getProperty('CALENDAR_IDS') || '["primary"]');
  if (!Array.isArray(ids) || !ids.length || ids.length > 8 || ids.some(id => typeof id !== 'string' || !id)) throw Error('configuration');
  const now = Math.floor(Date.now() / 1000), all = [];
  for (const id of ids) {
    let pageToken;
    for (let page = 0; page < 10; page++) {
      const options = {timeMin: new Date(now * 1000).toISOString(), timeMax: new Date((now + 7 * 86400) * 1000).toISOString(), singleEvents: true, orderBy: 'startTime', maxResults: 100, showDeleted: false};
      if (pageToken) options.pageToken = pageToken;
      const result = Calendar.Events.list(id, options);
      all.push(...(result.items || []));
      pageToken = result.nextPageToken;
      if (!pageToken) break;
      if (page === 9) throw Error('calendar too large');
    }
  }
  return {version: 1, generated_at: now, events: compactEvents(all, now, props.getProperty('HIDE_TITLES') === 'true')};
}
function output(value) {return ContentService.createTextOutput(JSON.stringify(value)).setMimeType(ContentService.MimeType.JSON);}
function doGet() {return output({error: 'Use authenticated POST'});}
function doPost(event) {
  try {
    if (!event?.postData?.contents || event.postData.contents.length > 256) return output({error: 'Unauthorized'});
    const body = JSON.parse(event.postData.contents), expected = PropertiesService.getScriptProperties().getProperty('DEVICE_KEY');
    if (!safeEqual(body.key, expected)) return output({error: 'Unauthorized'});
    // Recompute at most once per minute. Errors never masquerade as an empty agenda.
    const cache = CacheService.getScriptCache(), cached = cache.get('agenda-v1');
    if (cached) return output(JSON.parse(cached));
    const feed = makeFeed();cache.put('agenda-v1', JSON.stringify(feed), 60);return output(feed);
  } catch (_) {return output({error: 'Calendar unavailable'});}
}
// Run once in the editor to authorize read-only calendar access. No event data is logged.
function authorizeCalendar() {Calendar.Events.list('primary', {maxResults: 1});}
