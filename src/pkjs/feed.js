/*
 * feed.js — one kind of report for the watch, sent no oftener than it
 * has to be.
 *
 * A message wakes the watch and its radio. So a report goes out only if
 * it differs from the last one sent, and then no sooner after it than
 * the feed's interval (a setting); the same report goes out again only
 * as the watch's copy nears its end. Each message says how long it is
 * good for. After that the watch takes the reading down, so a phone
 * that is away, or a source that has gone quiet, does not leave an old
 * figure up.
 *
 *   var feed = new Feed('weather', intervalMs, toMessage);
 *   feed.offer(key, value, validUntilMs);   // a subscription's latest
 *   feed.poll(key, value);                  // a lookup's answer
 *   feed.last(key, value);                  // sent once, and not kept up
 *   feed.drop();                            // the source has gone
 *
 * Who repeats an unchanged report is the difference between the first
 * three. A subscription only speaks when something changes, so what it
 * offered is repeated here, on a timer, until it is dropped: the source
 * has to say when it has nothing. A lookup comes round again by itself,
 * and its answer is repeated only by the next one that agrees with it:
 * lookups that fail leave the watch's copy to run out.
 *
 * `key` is what makes two reports the same one. toMessage(value, ttl)
 * builds the AppMessage; ttl is the minutes it is good for. intervalMs()
 * is read every time, and 0 from it means nothing is sent.
 */

/* The same report is sent again once this old, and never sooner. */
var RESEND_MIN_MS = 60 * 60 * 1000;

/* A message the watch did not take is tried again after this long. */
var RETRY_MS = 60 * 1000;

/* A source can say when its report runs out (validUntilMs). One that is
 * this far past that is not sent, however it got to be: the watch's copy
 * is left to run out too. */
var STALE_GRACE_MS = 5 * 60 * 1000;

function Feed(name, intervalMs, toMessage) {
  this.name = name;
  this.intervalMs = intervalMs;
  this.toMessage = toMessage;
  this.latest = null;      /* { key, value, validUntilMs, repeat } */
  this.sentKey = null;     /* what the watch was last told, and when */
  this.sentAt = 0;
  this.failedAt = 0;
  this.sending = false;
  this.timer = null;
}

/* An unchanged report is repeated after this long. */
Feed.prototype.resendMs = function resendMs() {
  return Math.max(this.intervalMs(), RESEND_MIN_MS);
};

/* Minutes a report is good for: two repeats, and an interval's worth of
 * slack, so one missed message does not blank the reading. */
Feed.prototype.ttlMinutes = function ttlMinutes() {
  return Math.round((2 * this.resendMs() + this.intervalMs()) / 60000);
};

Feed.prototype.offer = function offer(key, value, validUntilMs) {
  this.latest = { key: String(key), value: value,
                  validUntilMs: validUntilMs || 0, repeat: 'timer' };
  this.pump(true);
};

Feed.prototype.poll = function poll(key, value) {
  this.latest = { key: String(key), value: value, validUntilMs: 0, repeat: 'poll' };
  this.pump(true);
};

/* For "nothing to show": the watch needs telling once, not reminding. */
Feed.prototype.last = function last(key, value) {
  this.latest = { key: String(key), value: value, validUntilMs: 0, repeat: 'never' };
  this.pump(true);
};

Feed.prototype.drop = function drop() {
  this.latest = null;
  this.pump(false);
};

/* Sends the latest report if it is due, or sets the one timer for when
 * it will be. Called whenever anything that decides that has changed;
 * `fresh` when that is the report itself, just come. */
Feed.prototype.pump = function pump(fresh) {
  var self = this;
  if (this.timer !== null) {
    clearTimeout(this.timer);
    this.timer = null;
  }
  var report = this.latest;
  if (!report || this.sending || !this.intervalMs()) return;
  var changed = report.key !== this.sentKey;
  if (!changed && report.repeat === 'never') return;
  if (!changed && report.repeat === 'poll' && !fresh) return;

  var now = Date.now();
  var due = 0;
  if (this.sentKey !== null) {
    due = this.sentAt + (changed ? this.intervalMs() : this.resendMs());
  }
  if (this.failedAt) due = Math.max(due, this.failedAt + RETRY_MS);
  if (now < due) {
    /* A lookup's unchanged answer does not wait: the next one will do. */
    if (!changed && report.repeat === 'poll') return;
    this.timer = setTimeout(function onDue() {
      self.timer = null;
      self.pump(false);
    }, due - now);
    return;
  }
  if (report.validUntilMs && now > report.validUntilMs + STALE_GRACE_MS) {
    console.log(this.name + ' out of date: not sent');
    return;
  }

  this.sending = true;
  Pebble.sendAppMessage(
    this.toMessage(report.value, this.ttlMinutes()),
    function onSent() {
      self.sending = false;
      self.failedAt = 0;
      self.sentKey = report.key;
      self.sentAt = Date.now();
      console.log(self.name + ' sent: ' + report.key);
      self.pump(false);   /* a newer report may have come; else, the repeat */
    },
    function onFail(e) {
      self.sending = false;
      self.failedAt = Date.now();
      console.log(self.name + ' send failed: ' + JSON.stringify(e));
      self.pump(false);
    }
  );
};

module.exports = Feed;
