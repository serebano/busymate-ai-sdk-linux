# Unread follow-ups: badge and message bubble in your Linux app

When the assistant follows up with a person (or answers while the chat is closed), your GTK4 app can show it where the person is: a **count badge on your chat launcher** and a **small message bubble** with the first sentence. A click opens the chat at that message. It works while the chat window is closed and after the window was in the background.

## At a glance

- **You get:** a count badge on your chat button and a bubble with the message, when the mate writes while the chat is closed.
- **You do:** paste the four lines below.
- **Clicks:** the bubble opens the chat at that message; the close button closes the bubble and keeps the badge.

```c
#include <busymate/busymate.h>

BusymateFollowups *followups = busymate_followups_new ("acme", NULL, NULL);   /* chat address defaults to https://busymate.ai/chat/w/acme */
busymate_followups_start (followups);                                          /* (1) app start: restores the badge */
busymate_followups_attach (followups, web_view);                               /* (1) before the chat's first load */
g_signal_connect (followups, "open-chat-requested", G_CALLBACK (present_chat), app);   /* (3) a click shows your chat window */
gtk_overlay_add_overlay (GTK_OVERLAY (overlay), busymate_launcher_new (followups, "Acme support"));  /* (1)+(2) button, badge, bubble */
```

## How it works

The chat page and your app talk over one channel, a WebKit script message handler named `busymate` (`window.webkit.messageHandlers.busymate`; the same shape on iOS and macOS):

| Direction | Message | Meaning |
|---|---|---|
| chat to app | `support.chat.v1.unread` `{n, t, at}` | Unread count, first sentence (at most 80 characters, links removed), ISO time. `n: 0` clears the badge. |
| chat to app | `support.chat.v1.identity` `{v}` | An opaque, signed visitor token for this workspace. The SDK keeps it in the Secret Service (libsecret). |
| app to chat | `support.chat.v1.open` | The person clicked the launcher or the bubble: show the conversation. |

With the stored token the SDK also asks `POST /api/chat/unread` itself (header `X-Busymate-SDK: linux/<version>`): on `busymate_followups_start()`, whenever your window becomes active (after `busymate_followups_watch_window()`), and after `busymate_followups_chat_did_close()`. So the badge is right even when the web view was never loaded in this run.

## Set up

```c
/* 1. App start: restores the badge. `chat_uri` and `origins` are optional: pass them when you load
 *    another address (a mapped support host) and for extra exact https origins that may talk to the app. */
BusymateFollowups *followups = busymate_followups_new ("acme", NULL, NULL);
busymate_followups_start (followups);

/* 2. Where you create the chat web view, BEFORE its first load. */
busymate_followups_attach (followups, web_view);
busymate_followups_watch_window (followups, main_window);   /* refresh when the window becomes active (optional) */

/* 3. Show your chat window when the launcher or the bubble is clicked. */
g_signal_connect (followups, "open-chat-requested", G_CALLBACK (present_chat), app);
```

When your chat window goes away call `busymate_followups_chat_did_close()`. On your sign-out call `busymate_followups_reset()` (deletes the token, clears the badge).

## Built-in launcher and bubble

Plain GTK4, no libadwaita. The widgets follow the GTK theme (light and dark), the `gtk-enable-animations` setting and the accessibility tree.

```c
GtkWidget *launcher = busymate_launcher_new (followups, "Acme support");   /* opener bubbles + follow-up bubble + button */
gtk_widget_set_halign (launcher, GTK_ALIGN_END);
gtk_widget_set_valign (launcher, GTK_ALIGN_END);
gtk_overlay_add_overlay (GTK_OVERLAY (overlay), launcher);

/* or place the parts yourself */
busymate_launcher_button_new (followups);               /* round button with the count badge */
busymate_launcher_teaser_bubble_new (followups, "Acme support"); /* the follow-up bubble; shows nothing when there is none */
```

- **Click** the button or the bubble: `busymate_followups_open_chat()` emits `open-chat-requested`, then the chat shows the conversation. The badge clears when the chat reports the message seen.
- **Close button on the bubble** closes only the bubble. **The message stays unread**: the badge keeps its count, and the bubble returns only for a newer message (also after a restart).
- Counts above 99 show `99+`. The button, the bubble and the close control have accessible names and descriptions.
- Words: set the properties `launcher-label`, `teaser-title`, `teaser-fallback`, `dismiss-label` and `opener-title` on the `BusymateFollowups` object to your localized strings.

## Your own UI

```c
g_signal_connect (followups, "unread-changed", G_CALLBACK (on_unread), NULL);
/* void on_unread (BusymateFollowups *f, BusymateUnread *unread, gpointer data)
 *   unread->count, unread->preview (may be empty), unread->at (seconds since the epoch, 0 = unknown) */

BusymateUnread *u = busymate_followups_get_unread (followups);   /* the latest value (free with busymate_unread_free) */
BusymateUnread *t = busymate_followups_get_teaser (followups);   /* the message the bubble shows; NULL when dismissed */
```

Call `busymate_followups_open_chat()` from your own launcher and `busymate_followups_dismiss_teaser()` from your own bubble's close control. The objects are introspectable: Python, GJS, Vala and Rust bindings get the same API (`Busymate.Followups`).

## API

| API | What it does |
|---|---|
| `busymate_followups_new (assistant, chat_uri, origins)` | Makes the object for one assistant. |
| `busymate_followups_start ()` | Restores the badge and asks the server once. Call at app start. |
| `busymate_followups_attach () / _detach ()` | Installs / removes the `busymate` channel on a `WebKitWebView`. Attach before the first load. |
| `busymate_followups_watch_window ()` | Refreshes the badge whenever the window becomes active. |
| `busymate_followups_set_token_store ()` | Replaces libsecret with your own load/save callbacks. |
| `busymate_followups_set_state_directory ()` | Where the small state file lives (default `$XDG_DATA_HOME/busymate-ai-sdk`). |
| `busymate_followups_refresh_unread ()` | Asks `POST /api/chat/unread` now. |
| `busymate_followups_open_chat ()` | Launcher/bubble click: `open-chat-requested`, then `support.chat.v1.open` to the page (queued until the page is ready). |
| `busymate_followups_chat_did_close ()` | Your chat window closed. |
| `busymate_followups_dismiss_teaser ()` | Closes the bubble; the message stays unread. |
| `busymate_followups_reset ()` | Deletes the visitor token and clears the badge (sign-out). |
| signals `unread-changed`, `opener-changed`, `open-chat-requested` | The values and the click, for your own UI. |

## Security and privacy

- The channel hears only pages whose origin is `https://busymate.ai`, `https://<assistant>.busymate.ai`, the origin of your chat address, or an exact https origin you listed. WebKitGTK does not name the posting frame, so the top-level page must be on an allowed origin and a guard script removes the handler from every frame on another origin. Everything else is ignored.
- Every message is checked (type, field types, sizes: at most 16 KB, at most 8 keys). Unknown message types are dropped. The app-to-page message is a constant script; no text is ever spliced into it.
- The visitor token is opaque to the SDK, bound to the workspace by the server and carries no personal data. It is stored in the Secret Service (schema `ai.busymate.sdk.Visitor`, attributes service `ai.busymate.sdk.visitor` and the assistant slug), never logged and never placed in a URL. Build without libsecret (`-Dlibsecret=disabled`) and the token lives in memory for the run, unless you set your own token store.
- `POST /api/chat/unread` goes to the chat's own origin over https, without cookies, with a 10 s timeout; redirects are refused. `204` means nothing unread; an error leaves the last known count.
- No new permission, no push notification, no background task: the SDK asks only while your app runs.

## Check your integration

1. Open the chat once (the page hands the app its token), then close it.
2. Have a follow-up sent to that conversation.
3. Bring the window to the front: the launcher shows the badge and the bubble.
4. Click the bubble: your chat opens at the message and the badge clears. Click the close button instead: the bubble goes, the badge stays.

The example app (`example-app`) shows all of it: the launcher floats over the chat, the header bar has a screen field for openers, and the event pane logs the changes.
