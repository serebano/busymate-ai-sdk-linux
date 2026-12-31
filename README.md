# Busymate AI SDK for Linux — 1.1.2

## What it is for

This repository is for developers of **Linux desktop apps on GTK4**. With it, your app shows your Busymate AI assistant's chat inside its own window. People ask in your app; the assistant answers from what you gave it about your business, and your team can take over the conversation. If your users sign in to your app, the chat can know who they are.

You need a Busymate AI workspace. [Try it with your website address](https://busymate.ai/try?utm_source=github&utm_medium=readme&utm_campaign=busymate-ai-sdk-linux), without signing up.

## What is in it

Official independent Linux SDK for Busymate AI hosted chat: a C library on GTK4 and WebKitGTK 6.0 (`webkitgtk-6.0`), built with Meson, with GObject Introspection data (`Busymate-1.0`) for Python, JavaScript (GJS), Vala and Rust bindings. It provides `BusymateBridge` (identity wire v2, immutable build 2.0.0), `BusymateMicrophone` (microphone wire 1, adapter 1.0.0) and, from 1.1.0, `BusymateFollowups` (unread badge and bubble, openers) with a built-in GTK4 launcher. There is no v1 identity bridge on Linux.

## Install

Requirements: GTK ≥ 4.10, WebKitGTK 6.0 ≥ 2.42, GLib ≥ 2.76, json-glib ≥ 1.6, Meson ≥ 1.0 (the example also needs libsoup 3, which the SDK now uses for the follow-ups requests; libsecret ≥ 0.20 is optional and keeps the visitor token in the Secret Service). Ubuntu 24.04: `sudo apt install meson ninja-build gcc pkg-config libgtk-4-dev libwebkitgtk-6.0-dev libjson-glib-dev libsoup-3.0-dev libsecret-1-dev gobject-introspection libgirepository1.0-dev`. Fedora: `gtk4-devel webkitgtk6.0-devel json-glib-devel libsoup3-devel libsecret-devel gobject-introspection-devel`.

**As a Meson subproject (pinned).** Add `subprojects/busymate-ai-sdk-linux.wrap`:

```ini
[wrap-git]
url = https://github.com/serebano/busymate-ai-sdk-linux.git
revision = 1.1.2
depth = 1

[provide]
busymate-ai-sdk-1 = busymate_dep
```

then `dependency('busymate-ai-sdk-1', default_options: ['example=false', 'tests=false'])` in your `meson.build`.

**System install.** `git clone --branch 1.1.2 --depth 1 https://github.com/serebano/busymate-ai-sdk-linux.git && cd busymate-ai-sdk-linux && meson setup _build -Dexample=false && meson compile -C _build && sudo meson install -C _build`. Consumers use `pkg-config busymate-ai-sdk-1` and `#include <busymate/busymate.h>`; the typelib is `Busymate-1.0`. The [1.1.2 release](https://github.com/serebano/busymate-ai-sdk-linux/releases/tag/1.1.2) also attaches the source tarball and an Ubuntu 24.04 x86_64 build of the library (`usr/` tree with headers, `.pc`, `.gir`, `.typelib`), with `SHA256SUMS`. No distribution package (deb/rpm/Flatpak module) is claimed.

## Integrate

```c
#include <busymate/busymate.h>

const char *origins[] = { "https://support.acme.com", NULL };     /* your mapped support host, if any */
BusymateBridge *bridge = busymate_bridge_new ("acme", origins);
g_signal_connect (bridge, "get-account", G_CALLBACK (current_account_or_null), app);
g_signal_connect (bridge, "mint", G_CALLBACK (ask_your_backend), app);  /* answer with busymate_mint_request_return_token() */
busymate_bridge_install (bridge, web_view);

const char *chat[] = { "https://acme.busymate.ai", NULL };
BusymateMicrophone *microphone = busymate_microphone_new (web_view, chat);   /* optional */

webkit_web_view_load_uri (web_view, "https://acme.busymate.ai/?channel=desktop_sdk");
```

1. Read [identity and authentication](docs/identity.md).
2. Configure the [complete SDK reference](docs/configuration.md).
3. Follow [microphone and voice integration](docs/microphone.md), including PipeWire, Flatpak and Snap behaviour.
4. Add [unread follow-ups](docs/unread.md) and [openers](docs/openers.md) if you want the badge, the bubble and the assistant speaking first.
5. Validate on your target desktops using the acceptance checklist.

Install both before the first load, once per web view. The microphone permission step runs only when the user taps the chat's microphone or voice control; opening the chat never asks. The adapter grants WebKit capture for audio only, for an allowed origin, after that grant. Renderer (web process) crashes are handled by the bridge: it reloads the chat and sends `restored`.

## Follow-ups and openers (1.1.0)

The chat page and your app talk over one channel, the WebKit script message handler `busymate` (the same shape as the iOS and macOS SDKs). When the assistant follows up while the chat is closed, your app shows a launcher button with a count badge and a bubble with the first sentence; a click opens the chat at that message. Openers are the assistant speaking first on a screen of your app: bubbles, quick replies and a badge, chosen per screen in the Console. Openers are **on by default** (`busymate_followups_set_openers (f, FALSE, FALSE)` opts out); the workspace's Console Openers settings decide what shows.

```c
BusymateFollowups *followups = busymate_followups_new ("acme", NULL, NULL);
busymate_followups_start (followups);                          /* app start: restores the badge */
busymate_followups_attach (followups, web_view);               /* before the chat's first load */
g_signal_connect (followups, "open-chat-requested", G_CALLBACK (present_chat), app);
busymate_followups_set_screen (followups, "Plans");            /* when a screen appears (opener per screen) */
gtk_overlay_add_overlay (GTK_OVERLAY (overlay), busymate_launcher_new (followups, "Acme"));   /* plain GTK4, theme-aware */
```

The visitor token is kept in the Secret Service (libsecret; memory only when built without it) and `POST /api/chat/unread` runs on start, when the window becomes active and after the chat closes, so the badge is right even when the chat was never loaded in this run. No new permission, push or background task. Guides: [unread follow-ups](docs/unread.md) and [openers](docs/openers.md). Your own UI works too: the `unread-changed` and `opener-changed` signals and the getters, also from Python, GJS, Vala and Rust through the introspection data.

## Run the example app

```sh
meson setup _build && meson compile -C _build
_build/example-app/busymate-sdk-example
```

The GTK4 example consumes the library from this repository. The launcher floats over the chat, and the header bar has a screen field for openers. Its **Settings** dialog sets the chat URL, locale, exact origins, guest vs identified mode (the mint callback against your own HTTPS backend), the microphone adapter, close callbacks, `accountChanged()` and microphone revoke; the **Events** pane logs SDK callbacks without payloads. The default guest chat is `https://busymate.ai/chat/w/busyproxy?channel=desktop_sdk&locale=en`. See the [example guide](example-app/README.md).

## Download the adapter

`busymate-microphone.c` and `busymate-microphone.h` (microphone adapter 1.0.0, wire 1) ship in this SDK and are attached to every GitHub release, with `SHA256SUMS`:

`busymate-microphone.c`:

- Latest release: https://github.com/serebano/busymate-ai-sdk-linux/releases/latest/download/busymate-microphone.c
- Pinned, SDK 1.1.2: https://github.com/serebano/busymate-ai-sdk-linux/releases/download/1.1.2/busymate-microphone.c

`busymate-microphone.h`:

- Latest release: https://github.com/serebano/busymate-ai-sdk-linux/releases/latest/download/busymate-microphone.h
- Pinned, SDK 1.1.2: https://github.com/serebano/busymate-ai-sdk-linux/releases/download/1.1.2/busymate-microphone.h

- Checksums: https://github.com/serebano/busymate-ai-sdk-linux/releases/download/1.1.2/SHA256SUMS (`shasum -a 256 -c SHA256SUMS --ignore-missing`)

This repository and its releases are the only source of the adapter. busymate.ai no longer publishes adapter copies; its legacy `https://busymate.ai/sdk/microphone/1.0.0/` files stay frozen for existing integrations.

The SDK installs the adapter itself; the standalone file is for audit and vendoring.

## Build, test and versions

`python3 scripts/verify-release.py`, then `meson setup _build -Dintrospection=enabled && meson compile -C _build && meson test -C _build`. The `webkit` test suite needs a display (use `xvfb-run`).

CI (`sdk-check`, Ubuntu 24.04) builds the library, introspection data, tests and example; runs the unit tests (envelope parsing, origin checks, the unread and opener checks, caps, requests and seeding, example settings and mint client with a loopback redirect test), WebKitGTK integration tests under Xvfb (a real web view talking to the bridge and microphone adapter through the isolated-world transport, origin refusals, the follow-ups channel in both directions, and recovery after the web process is killed, over a local HTTPS server), a Python GI check, an Xvfb smoke run of the example against the live guest chat, and a consumer build against the installed SDK. It does not verify a real microphone, PipeWire capture, portal or Flatpak sandbox behaviour, or your backend identity flow: those need a physical Linux desktop.

Distribution 1.1.2 differs from identity wire 2/build 2.0.0 and microphone wire 1/adapter 1.0.0. The [release manifest](release-manifest.json) pins the source hashes; new bytes require a new SDK version. This repository owns Linux SDK releases; human integration guides on [busymate.ai](https://busymate.ai/docs/guides/linux-sdk?utm_source=github&utm_medium=readme&utm_campaign=busymate-ai-sdk-linux) are published by the hosted product. See the [changelog](CHANGELOG.md) and the [v2 wire contract](CONTRACT-v2.md).

**Release process.** Every release attaches each `adapterAssets` file of the [release manifest](release-manifest.json) under its basename, plus `SHA256SUMS` covering every attached asset; `scripts/verify-release.py` checks the adapter hashes.

## Part of Busymate AI

[Busymate AI](https://busymate.ai?utm_source=github&utm_medium=readme&utm_campaign=busymate-ai-sdk-linux) gives a business its own AI assistant. It answers customers on the website, in messaging apps, by email and inside the business's own apps, and hands over to a person when one is needed. The product itself is closed source; these are its public repositories:

- **Start here:** [busymate-ai](https://github.com/serebano/busymate-ai), with what the product is, issues and discussions
- **SDKs:** [Web](https://github.com/serebano/busymate-ai-sdk-web) · [iOS](https://github.com/serebano/busymate-ai-sdk-ios) · [Android](https://github.com/serebano/busymate-ai-sdk-android) · [macOS](https://github.com/serebano/busymate-ai-sdk-macos) · [Windows](https://github.com/serebano/busymate-ai-sdk-windows) · **Linux** (this one) · [Electron](https://github.com/serebano/busymate-ai-sdk-electron) · [Tauri](https://github.com/serebano/busymate-ai-sdk-tauri) · [Verify](https://github.com/serebano/busymate-ai-sdk-verify)
- **Plugins for AI apps:** [Claude](https://github.com/serebano/busymate-ai-plugin-anthropic) · [ChatGPT and Codex](https://github.com/serebano/busymate-ai-plugin-openai)
- **Integrations and apps:** [Shopify app](https://github.com/serebano/busymate-ai-connector-shopify) · [Desktop app downloads](https://github.com/serebano/busymate-ai-desktop)

[Documentation](https://busymate.ai/docs?utm_source=github&utm_medium=readme&utm_campaign=busymate-ai-sdk-linux) · [SDK overview](https://busymate.ai/docs/guides/sdks?utm_source=github&utm_medium=readme&utm_campaign=busymate-ai-sdk-linux) · [Report a problem](https://github.com/serebano/busymate-ai/issues/new/choose)

## License

[MIT](LICENSE)
