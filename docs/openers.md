# Openers: the assistant speaks first in your Linux app

When a person lands on a screen of your app, the assistant can already have said hello: one to three short bubbles above your chat launcher, a count badge, and quick replies. A click opens the chat with those messages already in the thread; a clicked reply is the person's first message. You choose per screen what it says in your Console (**Openers**), as fixed text or written by the assistant from your knowledge.

## At a glance

- **You get:** bubbles, quick replies and a badge on your chat button, for the screen the person is on.
- **You do:** call `busymate_followups_set_screen()` when a screen appears and load the chat through `busymate_followups_chat_uri()`. Openers are **on by default**; the workspace's Console Openers settings decide what shows.
- **Opt out:** `busymate_followups_set_openers (followups, FALSE, FALSE)`: the SDK then makes no opener request, runs no timer and keeps no opener state. A workspace without openers costs one small request per screen at most (a `204`).

```c
BusymateFollowups *followups = busymate_followups_new ("acme", NULL, NULL);   /* openers are on */
busymate_followups_start (followups);
busymate_followups_attach (followups, web_view);
busymate_followups_watch_window (followups, main_window);                      /* needed for "badge only under 480 px" */
busymate_followups_set_screen (followups, "Plans");                            /* when a screen appears */

gtk_overlay_add_overlay (GTK_OVERLAY (overlay), busymate_launcher_new (followups, "Acme"));

/* Load the chat through the SDK so a tapped opener starts the thread: */
char *first = busymate_followups_chat_uri (followups, "https://busymate.ai/chat/w/acme?channel=desktop_sdk");
webkit_web_view_load_uri (web_view, first);
/* ...and after a click on an opener (in "open-chat-requested"): */
char *seeded = busymate_followups_seeded_chat_uri (followups, "https://busymate.ai/chat/w/acme?channel=desktop_sdk");
if (seeded != NULL)                          /* NULL without a click on an opener */
  webkit_web_view_load_uri (web_view, seeded);
```

## How it works

1. `busymate_followups_set_screen (f, "Plans")` tells the SDK which screen the person is on. A key is at most 120 characters of letters, digits, space and `_ . / : -`; anything else means "no screen". Calling it again with the same key does nothing.
2. With openers on, the SDK asks the chat origin once per screen and language, with the visitor token the unread feature already keeps: `GET /api/openers/v1?a=<assistant>&p=<screen>&l=<language>&r=<returning 0|1>&s=linux`. `204` means this screen has no opener. Reusable public answers are kept in memory for up to five minutes, bounded to 32 entries and separated by visitor, screen, language and visit count.
3. The opener's trigger runs: `delay` waits that many seconds (0 to 60) on the screen. A desktop app shows `scroll` and `exit` triggers at once.
4. The caps decide whether it shows (below). When it does, the bubbles slide in one after the other (all at once when `gtk-enable-animations` is off), then the quick replies. The badge shows the number of bubbles.
5. A click on a bubble or the launcher opens the chat with `opener=<id>.<render>` on its address; a click on a quick reply adds `reply=<index>`. The chat starts the thread with the opener's messages and the reply as the first message from the person.

Changing screen hides the bubbles of the previous one (no event) and starts over for the new one.

## Caps

Defaults match the Console's, and the SDK keeps them on the device: **one opener per app launch, three per rolling 7 days, and 7 quiet days after the person closes one with the close button**.

```c
busymate_followups_set_opener_limits (followups, 1, 3, 7);   /* per launch, per 7 days, quiet days after dismiss; call before start */
```

A waiting follow-up wins: while a follow-up is unread (its bubble and badge show), the opener is held back and shows when the follow-up is read, if the caps still allow. Limits returned by the Console take precedence over the SDK defaults.

## Built-in bubbles

`busymate_launcher_new()` already includes them. Place them yourself:

```c
busymate_launcher_opener_bubbles_new (followups, "Acme");   /* shows nothing when there is no opener */
```

- **Click a bubble:** `busymate_followups_open_chat()` (`open-chat-requested` fires, the opener is seeded into the chat).
- **Click a quick reply:** `busymate_followups_tap_opener_reply (f, index)`: the same, with the reply as the first message.
- **Close button:** `busymate_followups_dismiss_opener()` closes the bubbles; **the badge stays until the chat opens** and the quiet days start.
- They follow the GTK theme (light and dark), the animations setting and accessibility (every bubble and reply is a button with an accessible name; the close control is labelled). Replies wrap like chips.
- Words: the `opener-title` and `dismiss-label` properties.
- The launcher badge shows `busymate_followups_get_badge_count()`: the unread count, or the opener's bubble count while that is higher.

## Your own UI

```c
g_signal_connect (followups, "opener-changed", G_CALLBACK (on_opener), NULL);
/* void on_opener (BusymateFollowups *f, BusymateOpener *opener, gpointer data)
 *   opener == NULL: nothing to show. Otherwise opener->messages (1 to 3), opener->quick_replies (0 to 4),
 *   opener->id, opener->render, opener->variant_id, opener->trigger_kind, opener->screen */
```

From your own UI call `busymate_followups_open_chat()` for a bubble, `busymate_followups_tap_opener_reply()` for a reply and `busymate_followups_dismiss_opener()` for the close control. The SDK reports `shown`, `tapped` and `dismissed` itself; `replied` is credited by the server after an accepted reply, so Console's **Shown** tab and the workspace's learning see your own UI too.

## API

| API | What it does |
|---|---|
| `busymate_followups_set_openers (f, enabled, testing)` | Opt out with `enabled = FALSE` (default on); `testing = TRUE` previews a workspace in Testing mode. Before `start`. |
| `busymate_followups_set_opener_limits (f, per_visit, per_week, quiet_days)` | The caps. Before `start`. |
| `busymate_followups_set_screen (f, key)` | The screen the person is on; fetches and schedules its opener. |
| `busymate_followups_get_opener ()`, `_get_opener_badge ()`, `_get_badge_count ()` | The opener showing; what it adds to the badge; the badge number. |
| signal `opener-changed` | The opener showing, or `NULL`. |
| `busymate_followups_tap_opener_reply (f, index)` | A quick reply was tapped. |
| `busymate_followups_dismiss_opener ()` | Close button: close the bubbles, keep the badge. |
| `busymate_followups_chat_uri ()` / `_seeded_chat_uri ()` | The chat address with launch parameters, plus the opener seed after a click (`_seeded_chat_uri` returns `NULL` without one). |

## Security and privacy

- Requests go to the chat's own origin over https, with no cookies, a 10 s timeout and redirects refused. They carry the assistant, screen key, language, new/returning, `linux` and the opaque visitor token if the SDK has one. Nothing else leaves the device: no machine id, no advertising id.
- The answer is checked: at most 8 KB and valid identifiers. The SDK retains at most 3 messages of 300 characters and 4 replies of 60, removes control characters and rejects invalid required fields.
- Events (`POST /api/openers/v1/event`) are fire and forget, once per presentation, with the opener id, render, variant, screen and event name.
- The caps and screen visit counts are kept in a small JSON file (`$XDG_DATA_HOME/busymate-ai-sdk/followups-<assistant>.json`, mode 0600; timestamps and counts only). Message text is never written to disk.
- No new permission, push or background task.

## Check your integration

1. Turn an opener on for a screen in Console (**Openers**; use *testing* mode first, `busymate_followups_set_openers (f, TRUE, TRUE)`).
2. Open that screen: after its delay the bubbles and the badge appear on your launcher.
3. Click a quick reply: your chat opens with the opener in the thread and the reply as your first message.
4. Restart the app: no second opener within the caps. Click the close button instead: the bubbles go, the badge stays, and seven quiet days start.

## Console settings and test mode

The SDK sends named screens as `screen:Plans`; a path such as `/pricing` stays a path. Use the corresponding key in Console targeting.

Quick replies send a `tapped` event with the reply index. The server records `replied` only after the chat accepts that reply. The selected variant, screen and test marker travel into the seeded chat, keeping Shown and Learning attached to the right opener. Test impressions do not update learning counters.

Screen transitions include `n`, the number of visits to that screen for this assistant. Repeating the current screen key or refreshing unread does not add a visit; call `busymate_followups_set_screen()` when navigation changes (pass an empty string when leaving a screen). Native and desktop apps persist counts locally. This enables Console rules such as showing on the second visit.

## Private answers and sound

`private: true` and HTTP `private` / `no-store` answers are never kept in the reusable opener cache. Opener message text is never persisted. Visitor-token changes and sign-out cancel pending text and clear displayed openers, reusable answers and pending seed metadata. Call `busymate_followups_reset()` when your app signs the user out or changes accounts.

Sound is off by default and enabled only by the Console `sound` setting; the SDK then asks GTK to play the display's bell (`gdk_display_beep`). No new permission is requested.

## Linux notes

- The SDK is the GTK4 port of the iOS 1.1.0 engine; names, caps, events and seeding are identical. The platform value sent to the server is `linux`.
- There is no `small_screen_badge_only` special case on the desktop: the bubbles always show.
- `busymate_followups_attach()` installs the channel on your web view before its first load.
