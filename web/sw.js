// ParlorNet Play's service worker. It is here for notifications only: it keeps nothing and answers no requests,
// since Play is no use without its parlor. A message from the Play extension names its kind, the table, the game
// and the other player, and for someone sitting down what they play with. It says nothing about the game itself.
"use strict";

self.addEventListener("install", function () { self.skipWaiting(); });
self.addEventListener("activate", function (e) { e.waitUntil(self.clients.claim()); });

// the notification's words: d.k is the kind, d.g the game, d.w the other player, d.t the table, d.v what they play with
function words(d) {
  var game = d.g || "a game", who = d.w || "", n = d.t ? String(d.t) : "";
  var at = n ? " at table " + n : "";
  var here = n ? "This is table " + n + "." : "";
  if (d.k === "turn") return {title: "Your turn in " + game, body: who ? "You are playing against " + who + at + "." : here};
  if (d.k === "end") return {title: "Your " + game + " game has ended", body: who ? "You played against " + who + at + "." : here};
  if (d.k === "join") {
    var via = d.v ? String(d.v) : "";
    return {title: (who || "Someone") + " sat down at your " + game + " table", body: via ? "They are playing " + via + at + "." : here};
  }
  return {title: "ParlorNet Play", body: here};
}

self.addEventListener("push", function (e) {
  var d = {};
  try { d = e.data ? e.data.json() : {}; } catch (x) { d = {}; }
  var w = words(d), table = /^\d{1,9}$/.test(String(d.t || "")) ? String(d.t) : "";
  e.waitUntil(self.registration.showNotification(w.title, {
    body: w.body, icon: "icon-192.png", tag: table ? "pn" + table : "pn", renotify: true,
    data: {url: new URL(table ? "./#/table/" + table : "./", self.registration.scope).href}
  }));
});

// a notification pressed: Play's window, if one is open, goes to the table; otherwise a new one opens there
self.addEventListener("notificationclick", function (e) {
  e.notification.close();
  var url = (e.notification.data && e.notification.data.url) || self.registration.scope;
  e.waitUntil(self.clients.matchAll({type: "window", includeUncontrolled: true}).then(function (list) {
    var open = list.filter(function (c) { return c.url.indexOf(self.registration.scope) === 0; })[0];
    if (open) return open.focus().then(function (c) { return c && c.navigate ? c.navigate(url).catch(function () { return c; }) : c; });
    return self.clients.openWindow(url);
  }));
});
