/* Busymate AI SDK for Linux — follow-ups (unread badge + bubble) and openers (the assistant speaks first).
 *
 * The chat page and the app talk over one channel, the WebKit script message handler `busymate`
 * (`window.webkit.messageHandlers.busymate`, exactly the iOS shape):
 *
 *   page -> app   support.chat.v1.unread   {n, t, at}   unread count, first sentence, time
 *                 support.chat.v1.identity {v}          opaque visitor token (kept in libsecret)
 *   app -> page   support.chat.v1.open                  "show the conversation" (launcher or bubble clicked)
 *
 * Only frames on Busymate's chat origins for your assistant (plus the exact https origins you list) are
 * heard; every message is schema-checked and unknown types are dropped. With the token the SDK also asks
 * `POST /api/chat/unread` on start and whenever the window becomes active, so the launcher shows the
 * badge and the follow-up bubble while the chat is closed. Openers (`GET /api/openers/v1`) are on by
 * default; busymate_followups_set_openers (self, FALSE, FALSE) opts out.
 *
 * Use:
 *
 *   BusymateFollowups *f = busymate_followups_new ("acme", NULL, NULL);
 *   busymate_followups_start (f);                          // app start: restores the badge
 *   busymate_followups_attach (f, web_view);               // before the chat's first load
 *   g_signal_connect (f, "open-chat-requested", G_CALLBACK (present_chat), app);
 *   busymate_followups_set_screen (f, "Plans");            // when a screen appears
 *   gtk_overlay_add_overlay (overlay, busymate_launcher_new (f, "Acme"));
 */
#define BUSYMATE_COMPILATION
#include "busymate/busymate-followups.h"
#include "busymate/busymate-version.h"
#include "busymate-followups-core-private.h"
#include "busymate-core-private.h"

#include <libsoup/soup.h>
#include <string.h>
#ifdef HAVE_LIBSECRET
#include <libsecret/secret.h>
#endif

#define SERVICE "ai.busymate.sdk.visitor"
#define REQUEST_TIMEOUT 10

enum {
  PROP_0,
  PROP_ASSISTANT,
  PROP_LAUNCHER_LABEL,
  PROP_TEASER_TITLE,
  PROP_TEASER_FALLBACK,
  PROP_DISMISS_LABEL,
  PROP_OPENER_TITLE,
  N_PROPS
};

enum {
  SIGNAL_UNREAD_CHANGED,
  SIGNAL_OPENER_CHANGED,
  SIGNAL_OPEN_CHAT_REQUESTED,
  N_SIGNALS
};

static GParamSpec *properties[N_PROPS];
static guint signals[N_SIGNALS];

struct _BusymateFollowups {
  GObject                   parent_instance;

  char                     *assistant;
  char                     *chat_uri;
  char                    **extra_origins;
  char                    **allowed;
  char                     *api_origin;

  /* texts */
  char                     *launcher_label;
  char                     *teaser_title;
  char                     *teaser_fallback;
  char                     *dismiss_label;
  char                     *opener_title;

  /* token + state */
  char                     *token;
  gboolean                  token_loaded;
  gboolean                  token_loading;
  BusymateTokenLoadFunc     token_load;
  BusymateTokenSaveFunc     token_save;
  gpointer                  token_data;
  GDestroyNotify            token_destroy;
  char                     *state_dir;
  char                     *state_path;
  BusymateFollowupsState    stored;
  BusymateUnreadState       state;
  gboolean                  started;

  /* openers (all of this stays empty while openers are off) */
  gboolean                  openers_on;
  gboolean                  openers_testing;
  BusymateOpenerLimits     *limits;
  char                     *screen;
  BusymateOpener           *opener;
  gint                      opener_badge;
  BusymateOpener           *held_opener;
  BusymateOpener           *held_control;
  struct { BusymateOpener *opener; gint reply; } pending_seed;
  GHashTable               *opener_cache;       /* key -> BusymateOpener* or NULL (none), owned */
  GHashTable               *opener_cache_at;    /* key -> gint64 seconds */
  guint                     opener_timer;

  /* network */
  SoupSession              *session;
  GCancellable             *refresh_cancellable;
  GCancellable             *opener_cancellable;

  /* the channel */
  WebKitWebView            *web_view;
  WebKitUserContentManager *manager;
  WebKitUserScript         *guard_script;
  gulong                    message_id;
  gulong                    load_id;
  GtkWindow                *window;
  gulong                    active_id;
  gulong                    width_id;
  guint                     width_tick;         /* frame tick: GTK 4 emits no signal on a user resize */
  gdouble                   window_width;       /* logical px; < 0 = not measured */
  gboolean                  page_listening;
  gboolean                  pending_open;
};

G_DEFINE_FINAL_TYPE (BusymateFollowups, busymate_followups, G_TYPE_OBJECT)

static void refresh_unread_now (BusymateFollowups *self);
static void apply_unread (BusymateFollowups *self, const BusymateUnread *value);
static void load_opener (BusymateFollowups *self);
static void flush_open (BusymateFollowups *self);

/* ── helpers ────────────────────────────────────────────────────────────── */

static gdouble
now_seconds (void)
{
  return (gdouble) g_get_real_time () / 1e6;
}

static void
persist (BusymateFollowups *self)
{
  if (self->state_path == NULL)
    return;
  g_free (self->stored.dismissed_key);
  self->stored.dismissed_key = g_strdup (self->state.dismissed_key);
  busymate_fu_state_save (&self->stored, self->state_path);
}

static void
publish_unread (BusymateFollowups *self)
{
  g_signal_emit (self, signals[SIGNAL_UNREAD_CHANGED], 0, self->state.unread);
}

/* The opener whose bubbles show now: none while the Console asks for badge-only and the window is under 480 px. */
static BusymateOpener *
visible_opener (BusymateFollowups *self)
{
  return busymate_opener_shows_bubbles (self->opener, self->window_width) ? self->opener : NULL;
}

static void
publish_opener (BusymateFollowups *self)
{
  g_signal_emit (self, signals[SIGNAL_OPENER_CHANGED], 0, visible_opener (self));
}

static void
set_opener (BusymateFollowups *self, BusymateOpener *opener /* transfer full */, gint badge)
{
  gboolean changed = !busymate_opener_equal (self->opener, opener) || self->opener_badge != badge;

  busymate_opener_free (self->opener);
  self->opener = opener;
  self->opener_badge = badge;
  if (changed)
    publish_opener (self);
}

static void
cancel_opener_work (BusymateFollowups *self)
{
  if (self->opener_cancellable != NULL)
    {
      g_cancellable_cancel (self->opener_cancellable);
      g_clear_object (&self->opener_cancellable);
    }
  g_clear_handle_id (&self->opener_timer, g_source_remove);
}

/* Cancel everything and forget the opener (assistant changed, openers turned off, sign-out). */
static void
reset_openers (BusymateFollowups *self)
{
  cancel_opener_work (self);
  g_clear_pointer (&self->held_opener, busymate_opener_free);
  g_clear_pointer (&self->held_control, busymate_opener_free);
  g_clear_pointer (&self->pending_seed.opener, busymate_opener_free);
  self->pending_seed.reply = -1;
  g_hash_table_remove_all (self->opener_cache);
  g_hash_table_remove_all (self->opener_cache_at);
  if (self->opener != NULL || self->opener_badge != 0)
    set_opener (self, NULL, 0);
}

static const char *
current_token (BusymateFollowups *self)
{
  return self->token;
}

/* ── token store ────────────────────────────────────────────────────────── */

#ifdef HAVE_LIBSECRET
static const SecretSchema token_schema = {
  "ai.busymate.sdk.Visitor", SECRET_SCHEMA_NONE,
  { { "service", SECRET_SCHEMA_ATTRIBUTE_STRING }, { "account", SECRET_SCHEMA_ATTRIBUTE_STRING }, { NULL, 0 } }
};

static void
on_secret_lookup (GObject *source, GAsyncResult *result, gpointer data)
{
  BusymateFollowups *self = data;
  g_autoptr(GError) error = NULL;
  char *token = secret_password_lookup_finish (result, &error);

  self->token_loading = FALSE;
  if (token != NULL && busymate_fu_is_valid_token (token) && self->token == NULL)
    {
      self->token = g_strdup (token);
      self->token_loaded = TRUE;
      refresh_unread_now (self);
      if (self->openers_on && self->screen[0] != '\0' && self->opener == NULL)
        load_opener (self);
    }
  self->token_loaded = TRUE;
  if (token != NULL)
    secret_password_free (token);
  g_object_unref (self);
}

static void
on_secret_done (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr(GError) error = NULL;

  secret_password_store_finish (result, &error);
  if (error != NULL)
    g_debug ("could not keep the visitor token in the keyring: %s", error->message);
}

static void
on_secret_cleared (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr(GError) error = NULL;

  secret_password_clear_finish (result, &error);
}
#endif

static void
token_store_load (BusymateFollowups *self)
{
  if (self->token_loaded || self->token_loading)
    return;
  if (self->token_load != NULL)
    {
      char *token = self->token_load (self->assistant, self->token_data);

      self->token_loaded = TRUE;
      if (token != NULL && busymate_fu_is_valid_token (token))
        self->token = token;
      else
        g_free (token);
      return;
    }
#ifdef HAVE_LIBSECRET
  self->token_loading = TRUE;
  secret_password_lookup (&token_schema, NULL, on_secret_lookup, g_object_ref (self),
                          "service", SERVICE, "account", self->assistant, NULL);
#else
  self->token_loaded = TRUE;   /* no keyring in this build: the token lives in memory for this run only */
#endif
}

static void
token_store_save (BusymateFollowups *self, const char *token)
{
  if (self->token_save != NULL)
    {
      self->token_save (self->assistant, token, self->token_data);
      return;
    }
#ifdef HAVE_LIBSECRET
  if (token != NULL)
    {
      g_autofree char *label = g_strdup_printf ("Busymate AI visitor (%s)", self->assistant);

      secret_password_store (&token_schema, SECRET_COLLECTION_DEFAULT, label, token, NULL, on_secret_done, NULL,
                             "service", SERVICE, "account", self->assistant, NULL);
    }
  else
    secret_password_clear (&token_schema, NULL, on_secret_cleared, NULL,
                           "service", SERVICE, "account", self->assistant, NULL);
#endif
}

static void
accept_identity (BusymateFollowups *self, const char *token)
{
  if (!busymate_fu_is_valid_token (token) || g_strcmp0 (self->token, token) == 0)
    return;
  reset_openers (self);
  g_free (self->token);
  self->token = g_strdup (token);
  self->token_loaded = TRUE;
  token_store_save (self, token);
  /* A first launch: the chat sends the token after the host set the first screen. The reset above dropped that
   * screen's request, so ask again with the new token, or the first screen is left without its opener. */
  if (self->started && self->openers_on && self->screen[0] != '\0')
    load_opener (self);
}

/* ── network ────────────────────────────────────────────────────────────── */

static SoupMessage *
new_message (BusymateFollowups *self, const char *method, const char *uri, const char *body)
{
  SoupMessage *message = soup_message_new (method, uri);

  if (message == NULL)
    return NULL;
  soup_message_add_flags (message, SOUP_MESSAGE_NO_REDIRECT);   /* the visitor token goes only to the origin asked */
  {
    g_autofree char *sdk = g_strconcat ("linux/", BUSYMATE_SDK_VERSION, NULL);

    soup_message_headers_replace (soup_message_get_request_headers (message), "X-Busymate-SDK", sdk);
  }
  if (body != NULL)
    {
      g_autoptr(GBytes) bytes = g_bytes_new (body, strlen (body));

      soup_message_set_request_body_from_bytes (message, "text/plain", bytes);
    }
  return message;
}

static void
on_ignored (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr(GError) error = NULL;
  GBytes *bytes = soup_session_send_and_read_finish (SOUP_SESSION (source), result, &error);

  g_clear_pointer (&bytes, g_bytes_unref);
}

/* Fire and forget: no retry, no cookies, the answer is ignored. */
static void
send_opener_event (BusymateFollowups *self, BusymateOpenerEvent event, const BusymateOpener *opener, gint reply)
{
  g_autofree char *uri = busymate_fu_opener_event_uri (self->api_origin);
  g_autofree char *body = busymate_fu_opener_event_body (event, opener, self->assistant, current_token (self), reply);
  g_autoptr(SoupMessage) message = NULL;

  if (uri == NULL || body == NULL)
    return;
  message = new_message (self, "POST", uri, body);
  if (message != NULL)
    soup_session_send_and_read_async (self->session, message, G_PRIORITY_DEFAULT, NULL, on_ignored, NULL);
}

typedef struct {
  BusymateFollowups *self;
  SoupMessage       *message;
} RefreshRequest;

static void
on_refresh_done (GObject *source, GAsyncResult *result, gpointer data)
{
  RefreshRequest *request = data;
  BusymateFollowups *self = request->self;
  g_autoptr(GError) error = NULL;
  g_autoptr(GBytes) bytes = soup_session_send_and_read_finish (SOUP_SESSION (source), result, &error);
  BusymateUnread *value = NULL;

  if (error == NULL || !g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    {
      g_clear_object (&self->refresh_cancellable);
      if (bytes != NULL)
        {
          gsize length = 0;
          const char *body = g_bytes_get_data (bytes, &length);

          if (busymate_fu_unread_answer (soup_message_get_status (request->message), body, length, &value))
            apply_unread (self, value);
          busymate_unread_free (value);
        }
    }
  g_object_unref (request->message);
  g_object_unref (self);
  g_free (request);
}

static void
refresh_unread_now (BusymateFollowups *self)
{
  g_autofree char *uri = NULL;
  g_autofree char *body = NULL;
  SoupMessage *message;
  RefreshRequest *request;

  if (self->refresh_cancellable != NULL || current_token (self) == NULL)
    return;
  uri = busymate_fu_unread_uri (self->api_origin);
  body = busymate_fu_unread_body (self->assistant, current_token (self));
  if (uri == NULL || body == NULL)
    return;
  message = new_message (self, "POST", uri, body);
  if (message == NULL)
    return;
  request = g_new0 (RefreshRequest, 1);
  request->self = g_object_ref (self);
  request->message = message;
  self->refresh_cancellable = g_cancellable_new ();
  soup_session_send_and_read_async (self->session, message, G_PRIORITY_DEFAULT, self->refresh_cancellable,
                                    on_refresh_done, request);
}

/* ── state changes ──────────────────────────────────────────────────────── */

static void
apply_unread (BusymateFollowups *self, const BusymateUnread *value)
{
  if (!busymate_unread_state_apply (&self->state, value))
    return;
  persist (self);
  publish_unread (self);
  if (!self->openers_on)
    return;
  /* A follow-up arrived (bubbles give way) or was read (a held opener may show). */
  if (self->state.unread->count > 0)
    {
      if (self->opener != NULL && self->opener->followups_win)
        set_opener (self, NULL, 0);
    }
  else if (self->held_opener != NULL && self->opener == NULL)
    load_opener (self);
}

/* ── openers ────────────────────────────────────────────────────────────── */

static const BusymateOpenerLimits *
effective_limits (BusymateFollowups *self, const BusymateOpener *opener)
{
  return opener->limits != NULL ? opener->limits : self->limits;
}

static void
present_opener (BusymateFollowups *self, BusymateOpener *held)
{
  gdouble now;

  if (!self->openers_on || g_strcmp0 (self->screen, held->screen) != 0 || self->opener != NULL)
    return;
  /* A follow-up that waits wins: keep the opener, show it when that is read. */
  if (held->followups_win && self->state.unread->count > 0)
    return;
  now = now_seconds ();
  if (!busymate_opener_caps_allows (&self->stored.caps, now, effective_limits (self, held)))
    {
      g_clear_pointer (&self->held_opener, busymate_opener_free);
      return;
    }
  busymate_opener_caps_record_shown (&self->stored.caps, now);
  persist (self);
  {
    BusymateOpener *shown = busymate_opener_copy (held);
    gint badge = g_strv_length (shown->messages);

    g_clear_pointer (&self->held_opener, busymate_opener_free);
    if (shown->sound)
      gdk_display_beep (gdk_display_get_default ());
    send_opener_event (self, BUSYMATE_OPENER_EVENT_SHOWN, shown, -1);
    set_opener (self, shown, badge);
  }
}

static gboolean
on_opener_timer (gpointer data)
{
  BusymateFollowups *self = data;

  self->opener_timer = 0;
  if (self->held_opener != NULL)
    {
      g_autoptr(BusymateOpener) held = busymate_opener_copy (self->held_opener);

      present_opener (self, held);
    }
  return G_SOURCE_REMOVE;
}

/* Wait for the trigger, then show the held opener when the caps and a waiting follow-up allow. */
static void
schedule_opener (BusymateFollowups *self)
{
  guint delay;

  if (self->held_opener == NULL || self->opener != NULL)
    return;
  g_clear_handle_id (&self->opener_timer, g_source_remove);
  delay = self->held_opener->trigger_kind == BUSYMATE_TRIGGER_DELAY ? (guint) self->held_opener->trigger_value : 0;
  self->opener_timer = delay == 0 ? g_idle_add (on_opener_timer, self) : g_timeout_add_seconds (delay, on_opener_timer, self);
}

static void
hold_opener (BusymateFollowups *self, const BusymateOpener *found)
{
  busymate_opener_free (self->held_opener);
  self->held_opener = busymate_opener_copy (found);
  schedule_opener (self);
}

static gint
visits_for (BusymateFollowups *self, const char *screen)
{
  g_autofree char *key = busymate_fu_page_key (screen);

  return MAX (1, GPOINTER_TO_INT (g_hash_table_lookup (self->stored.visits, key)));
}

typedef struct {
  BusymateFollowups *self;
  SoupMessage       *message;
  char              *screen;
  char              *token;
  char              *cache_key;
} OpenerRequest;

static void
opener_request_free (OpenerRequest *request)
{
  g_object_unref (request->self);
  g_clear_object (&request->message);
  g_free (request->screen);
  g_free (request->token);
  g_free (request->cache_key);
  g_free (request);
}

static void
cache_put (BusymateFollowups *self, const char *key, const BusymateOpener *opener)
{
  gint64 *at = g_new (gint64, 1);

  if (g_hash_table_size (self->opener_cache) >= 32)
    {
      g_hash_table_remove_all (self->opener_cache);
      g_hash_table_remove_all (self->opener_cache_at);
    }
  *at = g_get_monotonic_time () / G_USEC_PER_SEC;
  g_hash_table_replace (self->opener_cache, g_strdup (key), busymate_opener_copy (opener));
  g_hash_table_replace (self->opener_cache_at, g_strdup (key), at);
}

static void
on_opener_answer (GObject *source, GAsyncResult *result, gpointer data)
{
  OpenerRequest *request = data;
  BusymateFollowups *self = request->self;
  g_autoptr(GError) error = NULL;
  g_autoptr(GBytes) bytes = soup_session_send_and_read_finish (SOUP_SESSION (source), result, &error);
  SoupMessage *message = request->message;
  gsize length = 0;
  const char *body;
  guint status;
  gboolean cacheable;

  if (error != NULL && g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    {
      opener_request_free (request);
      return;
    }
  g_clear_object (&self->opener_cancellable);
  if (bytes == NULL || !self->openers_on || g_strcmp0 (self->screen, request->screen) != 0 ||
      g_strcmp0 (self->token, request->token) != 0)
    {
      opener_request_free (request);
      return;
    }
  body = g_bytes_get_data (bytes, &length);
  status = soup_message_get_status (message);
  cacheable = busymate_fu_opener_cacheable (body, length,
                                            soup_message_headers_get_one (soup_message_get_response_headers (message), "Cache-Control"));
  if (status == 200)
    {
      g_autoptr(BusymateOpener) found = busymate_opener_parse (body, length, request->screen);

      if (found != NULL)
        {
          if (cacheable)
            cache_put (self, request->cache_key, found);
          hold_opener (self, found);
        }
    }
  else if (status == 204)
    {
      const char *holdout = soup_message_headers_get_one (soup_message_get_response_headers (message), "x-opener-holdout");
      BusymateOpener *control = busymate_fu_holdout (holdout, request->screen, self->openers_testing);

      if (control != NULL)
        {
          busymate_opener_free (self->held_control);
          self->held_control = control;
          send_opener_event (self, BUSYMATE_OPENER_EVENT_HELD, control, -1);
        }
      if (cacheable)
        cache_put (self, request->cache_key, NULL);
    }
  opener_request_free (request);
}

static void
load_opener (BusymateFollowups *self)
{
  g_autofree char *locale = NULL;
  g_autofree char *key = NULL;
  g_autofree char *uri = NULL;
  SoupMessage *message;
  const char * const *languages;
  const char *token;
  gint visits;
  gint64 now;
  OpenerRequest *request;
  gpointer cached;

  if (!self->openers_on || self->screen[0] == '\0')
    return;
  token = current_token (self);
  languages = g_get_language_names ();
  {
    g_autofree char *raw = g_strdup (languages[0] != NULL ? languages[0] : "en");
    char *dot = strchr (raw, '.');

    if (dot != NULL)
      *dot = '\0';
    for (char *p = raw; *p != '\0'; p++)
      if (*p == '_')
        *p = '-';
    locale = busymate_fu_locale_normalize (g_str_equal (raw, "C") || g_str_equal (raw, "POSIX") ? "en" : raw);
  }
  visits = visits_for (self, self->screen);
  key = g_strdup_printf ("%s|%s|%d|%s", self->screen, locale, visits, token != NULL ? token : "");
  now = g_get_monotonic_time () / G_USEC_PER_SEC;
  if (g_hash_table_lookup_extended (self->opener_cache, key, NULL, &cached))
    {
      gint64 *at = g_hash_table_lookup (self->opener_cache_at, key);

      if (at != NULL && now - *at < 300)
        {
          if (cached != NULL)
            hold_opener (self, cached);
          return;
        }
    }
  if (self->opener_cancellable != NULL)
    return;
  uri = busymate_fu_opener_get_uri (self->api_origin, self->assistant, self->screen, locale,
                                    token != NULL || busymate_opener_caps_has_history (&self->stored.caps), token,
                                    self->openers_testing, visits);
  if (uri == NULL)
    return;
  message = new_message (self, "GET", uri, NULL);
  if (message == NULL)
    return;
  request = g_new0 (OpenerRequest, 1);
  request->self = g_object_ref (self);
  request->message = message;
  request->screen = g_strdup (self->screen);
  request->token = g_strdup (token);
  request->cache_key = g_steal_pointer (&key);
  self->opener_cancellable = g_cancellable_new ();
  soup_session_send_and_read_async (self->session, message, G_PRIORITY_DEFAULT, self->opener_cancellable,
                                    on_opener_answer, request);
}

/* The person tapped the bubbles or a reply: report it, remember the opener for the chat address, retire it. */
static void
consume_opener (BusymateFollowups *self, const BusymateOpener *current, gint reply, BusymateOpenerEvent event)
{
  send_opener_event (self, event, current, reply);
  busymate_opener_free (self->pending_seed.opener);
  self->pending_seed.opener = busymate_opener_copy (current);
  self->pending_seed.reply = reply;
  g_clear_pointer (&self->held_opener, busymate_opener_free);
  g_clear_handle_id (&self->opener_timer, g_source_remove);
  set_opener (self, NULL, self->opener_badge);
}

/* ── the channel ────────────────────────────────────────────────────────── */

static gboolean
view_origin_allowed (BusymateFollowups *self)
{
  const char *uri = self->web_view != NULL ? webkit_web_view_get_uri (self->web_view) : NULL;
  g_autofree char *origin = uri != NULL ? busymate_origin_of_uri (uri) : NULL;

  return origin != NULL && busymate_origin_in_list (origin, (const char * const *) self->allowed);
}

static void
on_message (WebKitUserContentManager *manager, JSCValue *value, gpointer data)
{
  BusymateFollowups *self = data;
  g_autofree char *json = NULL;
  BusymateChatMessage message;

  /* WebKitGTK does not name the posting frame, so the top-level page must be on an allowed origin, and the
   * guard script removes the handler from every frame whose own origin is not (see attach). */
  if (!view_origin_allowed (self))
    return;
  if (jsc_value_is_string (value))
    json = jsc_value_to_string (value);
  else if (jsc_value_is_object (value))
    json = jsc_value_to_json (value, 0);
  if (json == NULL)
    return;
  if (!busymate_chat_message_parse (json, strlen (json), &message))
    return;
  self->page_listening = TRUE;
  if (message.type == BUSYMATE_CHAT_MESSAGE_IDENTITY)
    accept_identity (self, message.token);
  else
    apply_unread (self, message.unread);
  busymate_chat_message_clear (&message);
  flush_open (self);
}

/* Send `support.chat.v1.open` once the chat document can hear it. */
static void
flush_open (BusymateFollowups *self)
{
  if (!self->pending_open || !self->page_listening || self->web_view == NULL ||
      webkit_web_view_is_loading (self->web_view) || !view_origin_allowed (self))
    return;
  self->pending_open = FALSE;
  webkit_web_view_evaluate_javascript (self->web_view, BUSYMATE_FU_OPEN_SCRIPT, -1, NULL, NULL, NULL, NULL, NULL);
}

static void
on_load_changed (WebKitWebView *view, WebKitLoadEvent event, gpointer data)
{
  BusymateFollowups *self = data;

  if (event == WEBKIT_LOAD_STARTED || event == WEBKIT_LOAD_REDIRECTED)
    self->page_listening = FALSE;
}

static void
on_window_active (GtkWindow *window, GParamSpec *pspec, gpointer data)
{
  BusymateFollowups *self = data;

  if (gtk_window_is_active (window))
    busymate_followups_refresh_unread (self);
}

static void
on_window_width (GtkWindow *window, GParamSpec *pspec, gpointer data)
{
  gint width = gtk_widget_get_width (GTK_WIDGET (window));
  gint height = 0;

  if (width <= 0)
    gtk_window_get_default_size (window, &width, &height);
  if (width > 0)
    busymate_followups_set_window_width (data, width);
}

static gboolean
on_window_tick (GtkWidget *widget, GdkFrameClock *clock, gpointer data)
{
  gint width = gtk_widget_get_width (widget);

  if (width > 0)
    busymate_followups_set_window_width (data, width);
  return G_SOURCE_CONTINUE;
}

static char *
guard_script_source (BusymateFollowups *self)
{
  g_autoptr(JsonBuilder) builder = json_builder_new ();
  g_autoptr(JsonGenerator) generator = json_generator_new ();
  g_autoptr(JsonNode) root = NULL;
  g_autofree char *list = NULL;

  json_builder_begin_array (builder);
  for (gsize i = 0; self->allowed != NULL && self->allowed[i] != NULL; i++)
    json_builder_add_string_value (builder, self->allowed[i]);
  json_builder_end_array (builder);
  root = json_builder_get_root (builder);
  json_generator_set_root (generator, root);
  list = json_generator_to_data (generator, NULL);
  return g_strconcat ("(function(){try{var A=", list, ";if(A.indexOf(String(location.origin))<0){",
                      "var m=window.webkit&&window.webkit.messageHandlers;",
                      "if(m&&m.", BUSYMATE_FOLLOWUPS_HANDLER, "){Object.defineProperty(m,'", BUSYMATE_FOLLOWUPS_HANDLER,
                      "',{value:undefined,configurable:false,writable:false});}}}catch(_){}})();", NULL);
}

/**
 * busymate_followups_attach:
 * @self: a #BusymateFollowups
 * @web_view: the chat's web view
 *
 * Registers the script message handler `busymate` in the page world and a document-start guard script
 * that hides it from frames on other origins. Call it BEFORE the chat's first load. Safe to call again
 * for a new web view. It does not touch the identity bridge or the microphone adapter.
 *
 * Returns: %TRUE when installed
 */
gboolean
busymate_followups_attach (BusymateFollowups *self, WebKitWebView *web_view)
{
  g_autofree char *guard = NULL;
  g_autofree char *detailed = NULL;

  g_return_val_if_fail (BUSYMATE_IS_FOLLOWUPS (self), FALSE);
  g_return_val_if_fail (WEBKIT_IS_WEB_VIEW (web_view), FALSE);

  if (self->web_view != NULL)
    busymate_followups_detach (self);
  self->manager = g_object_ref (webkit_web_view_get_user_content_manager (web_view));
  if (!webkit_user_content_manager_register_script_message_handler (self->manager, BUSYMATE_FOLLOWUPS_HANDLER, NULL))
    {
      g_warning ("BusymateFollowups: a handler named %s is already registered", BUSYMATE_FOLLOWUPS_HANDLER);
      g_clear_object (&self->manager);
      return FALSE;
    }
  g_set_weak_pointer (&self->web_view, web_view);
  detailed = g_strconcat ("script-message-received::", BUSYMATE_FOLLOWUPS_HANDLER, NULL);
  self->message_id = g_signal_connect (self->manager, detailed, G_CALLBACK (on_message), self);
  guard = guard_script_source (self);
  self->guard_script = webkit_user_script_new (guard, WEBKIT_USER_CONTENT_INJECT_ALL_FRAMES,
                                               WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_START, NULL, NULL);
  webkit_user_content_manager_add_script (self->manager, self->guard_script);
  self->load_id = g_signal_connect (web_view, "load-changed", G_CALLBACK (on_load_changed), self);
  self->page_listening = FALSE;
  return TRUE;
}

/**
 * busymate_followups_detach:
 * @self: a #BusymateFollowups
 *
 * Removes the channel (when you dispose the web view). Safe to call twice.
 */
void
busymate_followups_detach (BusymateFollowups *self)
{
  g_return_if_fail (BUSYMATE_IS_FOLLOWUPS (self));

  if (self->web_view != NULL)
    g_clear_signal_handler (&self->load_id, self->web_view);
  g_clear_weak_pointer (&self->web_view);
  if (self->manager != NULL)
    {
      g_clear_signal_handler (&self->message_id, self->manager);
      if (self->guard_script != NULL)
        webkit_user_content_manager_remove_script (self->manager, self->guard_script);
      webkit_user_content_manager_unregister_script_message_handler (self->manager, BUSYMATE_FOLLOWUPS_HANDLER, NULL);
    }
  g_clear_pointer (&self->guard_script, webkit_user_script_unref);
  g_clear_object (&self->manager);
  self->page_listening = FALSE;
  self->pending_open = FALSE;
}

/**
 * busymate_followups_watch_window:
 * @self: a #BusymateFollowups
 * @window: (nullable): your main window
 *
 * Asks the server again whenever the window becomes active (the desktop's "foreground"), so the badge is
 * right after the person comes back to your app. It also follows the window's width: with the Console's
 * "small screens: badge only" on, a window narrower than 480 px shows the badge without the bubbles.
 */
void
busymate_followups_watch_window (BusymateFollowups *self, GtkWindow *window)
{
  g_return_if_fail (BUSYMATE_IS_FOLLOWUPS (self));

  if (self->window != NULL)
    {
      g_clear_signal_handler (&self->active_id, self->window);
      g_clear_signal_handler (&self->width_id, self->window);
      if (self->width_tick != 0)
        gtk_widget_remove_tick_callback (GTK_WIDGET (self->window), self->width_tick);
      self->width_tick = 0;
    }
  g_clear_weak_pointer (&self->window);
  if (window == NULL)
    return;
  g_set_weak_pointer (&self->window, window);
  self->active_id = g_signal_connect (window, "notify::is-active", G_CALLBACK (on_window_active), self);
  self->width_id = g_signal_connect (window, "notify::default-width", G_CALLBACK (on_window_width), self);
  self->width_tick = gtk_widget_add_tick_callback (GTK_WIDGET (window), on_window_tick, self, NULL);
  on_window_width (window, NULL, self);
}

/**
 * busymate_followups_set_window_width:
 * @self: a #BusymateFollowups
 * @width: the width in logical pixels of the window with your launcher
 *
 * With the Console's "small screens: badge only" on, a window narrower than 480 px shows the badge without
 * the bubbles. busymate_followups_watch_window() calls this for you; call it yourself on every resize when
 * you do not use that. Emits "opener-changed" when the bubbles appear or hide.
 */
void
busymate_followups_set_window_width (BusymateFollowups *self, gdouble width)
{
  gboolean before;

  g_return_if_fail (BUSYMATE_IS_FOLLOWUPS (self));
  if (width < 0 || self->window_width == width)
    return;
  before = visible_opener (self) != NULL;
  self->window_width = width;
  if (before != (visible_opener (self) != NULL))
    publish_opener (self);
}

/* ── public API ─────────────────────────────────────────────────────────── */

static void
rebuild_origins (BusymateFollowups *self)
{
  g_strfreev (self->allowed);
  self->allowed = busymate_fu_allowed_origins (self->assistant, self->chat_uri, (const char * const *) self->extra_origins);
  g_free (self->api_origin);
  self->api_origin = self->chat_uri != NULL ? busymate_origin_of_uri (self->chat_uri) : NULL;
  if (self->api_origin == NULL)
    self->api_origin = g_strdup ("https://busymate.ai");
}

/**
 * busymate_followups_new:
 * @assistant: your assistant slug (`acme` in `https://busymate.ai/chat/w/acme`)
 * @chat_uri: (nullable): the chat address your app loads; its origin also answers the unread question.
 *   Defaults to `https://busymate.ai/chat/w/<assistant>`.
 * @origins: (nullable) (array zero-terminated=1): extra exact https origins that may talk to the app
 *   (your mapped support host). No wildcards.
 *
 * Returns: (transfer full): a new #BusymateFollowups. An invalid slug leaves it inert.
 */
BusymateFollowups *
busymate_followups_new (const char *assistant, const char *chat_uri, const char * const *origins)
{
  BusymateFollowups *self = g_object_new (BUSYMATE_TYPE_FOLLOWUPS, NULL);

  self->assistant = g_strdup (assistant != NULL ? assistant : "");
  if (busymate_fu_is_valid_assistant (assistant))
    self->chat_uri = chat_uri != NULL ? g_strdup (chat_uri) : g_strdup_printf ("https://busymate.ai/chat/w/%s", assistant);
  else
    g_warning ("BusymateFollowups: the assistant slug is not valid; follow-ups are off.");
  self->extra_origins = g_strdupv ((char **) origins);
  rebuild_origins (self);
  return self;
}

const char *
busymate_followups_get_assistant (BusymateFollowups *self)
{
  g_return_val_if_fail (BUSYMATE_IS_FOLLOWUPS (self), NULL);
  return self->assistant;
}

void
busymate_followups_set_openers (BusymateFollowups *self, gboolean enabled, gboolean testing)
{
  g_return_if_fail (BUSYMATE_IS_FOLLOWUPS (self));

  if (self->openers_on != enabled || self->openers_testing != testing)
    reset_openers (self);
  self->openers_on = enabled;
  self->openers_testing = testing;
  if (enabled && self->started && self->screen[0] != '\0' && self->opener == NULL)
    load_opener (self);
}

void
busymate_followups_set_opener_limits (BusymateFollowups *self, gint per_visit, gint per_week, gint quiet_days_after_dismiss)
{
  g_return_if_fail (BUSYMATE_IS_FOLLOWUPS (self));

  busymate_opener_limits_free (self->limits);
  self->limits = busymate_opener_limits_new (per_visit, per_week, quiet_days_after_dismiss);
}

/**
 * busymate_followups_set_token_store: (skip)
 * @self: a #BusymateFollowups
 * @load: (scope notified) (nullable): reads the stored token (called once, before start)
 * @save: (scope notified) (nullable): keeps or deletes (token %NULL) it
 * @user_data: data for both
 * @destroy: (nullable): frees @user_data
 * Replaces the default store (the Secret Service through libsecret; memory only when the SDK was built
 * without libsecret). Keep the token as secret as a password and never log it.
 */
void
busymate_followups_set_token_store (BusymateFollowups *self, BusymateTokenLoadFunc load, BusymateTokenSaveFunc save,
                                    gpointer user_data, GDestroyNotify destroy)
{
  g_return_if_fail (BUSYMATE_IS_FOLLOWUPS (self));

  if (self->token_destroy != NULL)
    self->token_destroy (self->token_data);
  self->token_load = load;
  self->token_save = save;
  self->token_data = user_data;
  self->token_destroy = destroy;
}

/**
 * busymate_followups_set_state_directory:
 * @self: a #BusymateFollowups
 * @directory: (nullable): where the small state file lives (timestamps only); default
 *   `$XDG_DATA_HOME/busymate-ai-sdk`
 */
void
busymate_followups_set_state_directory (BusymateFollowups *self, const char *directory)
{
  g_return_if_fail (BUSYMATE_IS_FOLLOWUPS (self));

  g_free (self->state_dir);
  self->state_dir = g_strdup (directory);
}

/**
 * busymate_followups_start:
 * @self: a #BusymateFollowups
 *
 * Call once at app start (after the set-up calls). Restores the badge from the server when a visitor
 * token is stored, and keeps it fresh whenever the watched window becomes active.
 */
void
busymate_followups_start (BusymateFollowups *self)
{
  g_autofree char *default_dir = NULL;
  g_autofree char *dismissed = NULL;

  g_return_if_fail (BUSYMATE_IS_FOLLOWUPS (self));

  if (self->started || !busymate_fu_is_valid_assistant (self->assistant))
    return;
  self->started = TRUE;
  default_dir = g_build_filename (g_get_user_data_dir (), "busymate-ai-sdk", NULL);
  self->state_path = busymate_fu_state_path (self->state_dir != NULL ? self->state_dir : default_dir, self->assistant);
  busymate_fu_state_load (&self->stored, self->state_path);
  busymate_unread_state_clear (&self->state);
  busymate_unread_state_init (&self->state, self->stored.dismissed_key);
  if (self->limits == NULL)
    self->limits = busymate_opener_limits_new (1, 3, 7);
  token_store_load (self);
  refresh_unread_now (self);
  if (self->openers_on && self->screen[0] != '\0')
    load_opener (self);
}

void
busymate_followups_refresh_unread (BusymateFollowups *self)
{
  g_return_if_fail (BUSYMATE_IS_FOLLOWUPS (self));

  if (self->started)
    refresh_unread_now (self);
}

static void
perform_open (BusymateFollowups *self)
{
  self->opener_badge = 0;
  if (self->state.unread->count > 0)
    {
      /* The bubble has done its job; the badge stays until the chat reports the message seen. */
      busymate_unread_state_dismiss (&self->state);
      persist (self);
      publish_unread (self);
    }
  self->pending_open = TRUE;
  g_signal_emit (self, signals[SIGNAL_OPEN_CHAT_REQUESTED], 0);
  flush_open (self);
  publish_opener (self);
}

/**
 * busymate_followups_open_chat:
 * @self: a #BusymateFollowups
 *
 * The launcher or a bubble was clicked (call it from your own launcher UI too): emits
 * "open-chat-requested" so your app presents the chat, and tells the chat page to show the conversation.
 */
void
busymate_followups_open_chat (BusymateFollowups *self)
{
  g_return_if_fail (BUSYMATE_IS_FOLLOWUPS (self));

  if (self->opener != NULL)
    {
      g_autoptr(BusymateOpener) current = busymate_opener_copy (self->opener);

      consume_opener (self, current, -1, BUSYMATE_OPENER_EVENT_TAPPED);
    }
  perform_open (self);
}

void
busymate_followups_tap_opener_reply (BusymateFollowups *self, gint index)
{
  g_autoptr(BusymateOpener) current = NULL;

  g_return_if_fail (BUSYMATE_IS_FOLLOWUPS (self));

  if (self->opener == NULL || index < 0 || (guint) index >= g_strv_length (self->opener->quick_replies))
    {
      busymate_followups_open_chat (self);
      return;
    }
  current = busymate_opener_copy (self->opener);
  consume_opener (self, current, index, BUSYMATE_OPENER_EVENT_REPLIED);
  perform_open (self);
}

void
busymate_followups_dismiss_opener (BusymateFollowups *self)
{
  g_autoptr(BusymateOpener) current = NULL;

  g_return_if_fail (BUSYMATE_IS_FOLLOWUPS (self));

  if (self->opener == NULL)
    return;
  current = busymate_opener_copy (self->opener);
  send_opener_event (self, BUSYMATE_OPENER_EVENT_DISMISSED, current, -1);
  busymate_opener_caps_record_dismissed (&self->stored.caps, now_seconds ());
  persist (self);
  g_clear_pointer (&self->held_opener, busymate_opener_free);
  set_opener (self, NULL, self->opener_badge);
}

/**
 * busymate_followups_chat_did_close:
 * @self: a #BusymateFollowups
 *
 * Tell the SDK the chat window was closed: it asks the server again, so the badge is right.
 */
void
busymate_followups_chat_did_close (BusymateFollowups *self)
{
  g_return_if_fail (BUSYMATE_IS_FOLLOWUPS (self));

  self->pending_open = FALSE;
  g_clear_pointer (&self->pending_seed.opener, busymate_opener_free);
  busymate_followups_refresh_unread (self);
}

/**
 * busymate_followups_dismiss_teaser:
 * @self: a #BusymateFollowups
 *
 * Close the follow-up bubble. The message stays unread: the badge keeps its count, and the bubble
 * returns only for a newer message.
 */
void
busymate_followups_dismiss_teaser (BusymateFollowups *self)
{
  g_return_if_fail (BUSYMATE_IS_FOLLOWUPS (self));

  busymate_unread_state_dismiss (&self->state);
  persist (self);
  publish_unread (self);
}

/**
 * busymate_followups_reset:
 * @self: a #BusymateFollowups
 *
 * Forget this person (your sign-out): deletes the visitor token and the saved caps, and clears the badge.
 */
void
busymate_followups_reset (BusymateFollowups *self)
{
  g_return_if_fail (BUSYMATE_IS_FOLLOWUPS (self));

  if (self->token != NULL || self->token_save != NULL || self->token_loaded)
    token_store_save (self, NULL);
  g_clear_pointer (&self->token, g_free);
  self->token_loaded = TRUE;
  busymate_opener_caps_reset (&self->stored.caps);
  g_hash_table_remove_all (self->stored.visits);
  reset_openers (self);
  if (self->refresh_cancellable != NULL)
    {
      g_cancellable_cancel (self->refresh_cancellable);
      g_clear_object (&self->refresh_cancellable);
    }
  /* apply none */
  busymate_unread_free (self->state.unread);
  self->state.unread = busymate_unread_new (0, "", 0);
  g_clear_pointer (&self->state.dismissed_key, g_free);
  persist (self);
  publish_unread (self);
}

/**
 * busymate_followups_set_screen:
 * @self: a #BusymateFollowups
 * @key: the screen the person is on (at most 120 characters of letters, digits, space and `_ . / : -`)
 *
 * With openers on it asks the server for that screen's opener and shows it when its trigger fires. Call
 * it when a screen appears. With openers off it does nothing.
 */
void
busymate_followups_set_screen (BusymateFollowups *self, const char *key)
{
  g_autofree char *next = NULL;

  g_return_if_fail (BUSYMATE_IS_FOLLOWUPS (self));

  next = busymate_fu_screen_normalize (key);
  if (g_str_equal (next, self->screen))
    return;
  g_free (self->screen);
  self->screen = g_steal_pointer (&next);
  if (!self->openers_on)
    return;
  if (self->screen[0] != '\0')
    {
      g_autofree char *page = busymate_fu_page_key (self->screen);
      gint count = GPOINTER_TO_INT (g_hash_table_lookup (self->stored.visits, page));

      if (g_hash_table_size (self->stored.visits) < 64 || count > 0)
        g_hash_table_replace (self->stored.visits, g_strdup (page), GINT_TO_POINTER (MIN (1000000, count + 1)));
    }
  cancel_opener_work (self);
  g_clear_pointer (&self->held_opener, busymate_opener_free);
  if (self->opener != NULL || self->opener_badge != 0)
    set_opener (self, NULL, 0);
  if (self->started)
    {
      persist (self);
      load_opener (self);
    }
}

/**
 * busymate_followups_seeded_chat_uri:
 * @self: a #BusymateFollowups
 * @base: your chat address
 *
 * Returns: (transfer full) (nullable): the chat address with launch parameters and `opener=<id>.<render>`
 *   (and `reply=<index>`) when an opener (or its reply) was just clicked, else %NULL. Use it from your
 *   "open-chat-requested" handler when the chat web view is already loaded.
 */
char *
busymate_followups_seeded_chat_uri (BusymateFollowups *self, const char *base)
{
  g_return_val_if_fail (BUSYMATE_IS_FOLLOWUPS (self), NULL);

  if (self->pending_seed.opener == NULL)
    {
      g_autofree char *launched = NULL;
      char *held;

      /* A control group's mark rides on the next chat address, once. */
      if (self->held_control == NULL || self->held_control->variant_id == NULL)
        return NULL;
      launched = busymate_fu_launch_uri (base, BUSYMATE_SDK_VERSION, NULL);
      held = busymate_fu_held_uri (launched, self->held_control);
      g_clear_pointer (&self->held_control, busymate_opener_free);
      return held;
    }
  {
    g_autofree char *launched = busymate_fu_launch_uri (base, BUSYMATE_SDK_VERSION, NULL);
    char *seeded = busymate_fu_seed_uri (launched, self->pending_seed.opener, self->pending_seed.reply);

    g_clear_pointer (&self->pending_seed.opener, busymate_opener_free);
    self->pending_seed.reply = -1;
    return seeded;
  }
}

/**
 * busymate_followups_chat_uri:
 * @self: a #BusymateFollowups
 * @base: your chat address
 *
 * Returns: (transfer full): the chat address to load: launch parameters (`sdkVersion`, `hostAppId`), plus the
 *   opener seed when an opener was just clicked.
 */
char *
busymate_followups_chat_uri (BusymateFollowups *self, const char *base)
{
  char *seeded;
  GApplication *app;
  const char *id;

  g_return_val_if_fail (BUSYMATE_IS_FOLLOWUPS (self), NULL);

  seeded = busymate_followups_seeded_chat_uri (self, base);
  if (seeded != NULL)
    return seeded;
  app = g_application_get_default ();
  id = app != NULL ? g_application_get_application_id (app) : NULL;
  return busymate_fu_launch_uri (base, BUSYMATE_SDK_VERSION, id);
}

BusymateUnread *
busymate_followups_get_unread (BusymateFollowups *self)
{
  g_return_val_if_fail (BUSYMATE_IS_FOLLOWUPS (self), NULL);
  return busymate_unread_copy (self->state.unread);
}

BusymateUnread *
busymate_followups_get_teaser (BusymateFollowups *self)
{
  g_return_val_if_fail (BUSYMATE_IS_FOLLOWUPS (self), NULL);
  return busymate_unread_state_teaser (&self->state);
}

BusymateOpener *
busymate_followups_get_opener (BusymateFollowups *self)
{
  g_return_val_if_fail (BUSYMATE_IS_FOLLOWUPS (self), NULL);
  return busymate_opener_copy (visible_opener (self));
}

gint
busymate_followups_get_opener_badge (BusymateFollowups *self)
{
  g_return_val_if_fail (BUSYMATE_IS_FOLLOWUPS (self), 0);
  return self->opener_badge;
}

/* What the launcher badge shows: the unread count, or the opener's message count while that is higher. */
gint
busymate_followups_get_badge_count (BusymateFollowups *self)
{
  g_return_val_if_fail (BUSYMATE_IS_FOLLOWUPS (self), 0);
  return MAX (self->state.unread->count, self->opener_badge);
}

/* ── GObject ────────────────────────────────────────────────────────────── */

static void
set_text (char **field, const GValue *value, const char *fallback)
{
  g_free (*field);
  *field = g_value_dup_string (value);
  if (*field == NULL)
    *field = g_strdup (fallback);
}

static void
busymate_followups_set_property (GObject *object, guint id, const GValue *value, GParamSpec *pspec)
{
  BusymateFollowups *self = BUSYMATE_FOLLOWUPS (object);

  switch (id)
    {
    case PROP_LAUNCHER_LABEL: set_text (&self->launcher_label, value, "Chat"); break;
    case PROP_TEASER_TITLE: set_text (&self->teaser_title, value, "New message"); break;
    case PROP_TEASER_FALLBACK: set_text (&self->teaser_fallback, value, "You have a new message"); break;
    case PROP_DISMISS_LABEL: set_text (&self->dismiss_label, value, "Dismiss"); break;
    case PROP_OPENER_TITLE: set_text (&self->opener_title, value, "Assistant"); break;
    default: G_OBJECT_WARN_INVALID_PROPERTY_ID (object, id, pspec);
    }
}

static void
busymate_followups_get_property (GObject *object, guint id, GValue *value, GParamSpec *pspec)
{
  BusymateFollowups *self = BUSYMATE_FOLLOWUPS (object);

  switch (id)
    {
    case PROP_ASSISTANT: g_value_set_string (value, self->assistant); break;
    case PROP_LAUNCHER_LABEL: g_value_set_string (value, self->launcher_label); break;
    case PROP_TEASER_TITLE: g_value_set_string (value, self->teaser_title); break;
    case PROP_TEASER_FALLBACK: g_value_set_string (value, self->teaser_fallback); break;
    case PROP_DISMISS_LABEL: g_value_set_string (value, self->dismiss_label); break;
    case PROP_OPENER_TITLE: g_value_set_string (value, self->opener_title); break;
    default: G_OBJECT_WARN_INVALID_PROPERTY_ID (object, id, pspec);
    }
}

static void
busymate_followups_dispose (GObject *object)
{
  BusymateFollowups *self = BUSYMATE_FOLLOWUPS (object);

  busymate_followups_detach (self);
  busymate_followups_watch_window (self, NULL);
  cancel_opener_work (self);
  if (self->refresh_cancellable != NULL)
    {
      g_cancellable_cancel (self->refresh_cancellable);
      g_clear_object (&self->refresh_cancellable);
    }
  g_clear_object (&self->session);
  G_OBJECT_CLASS (busymate_followups_parent_class)->dispose (object);
}

static void
busymate_followups_finalize (GObject *object)
{
  BusymateFollowups *self = BUSYMATE_FOLLOWUPS (object);

  g_free (self->assistant);
  g_free (self->chat_uri);
  g_strfreev (self->extra_origins);
  g_strfreev (self->allowed);
  g_free (self->api_origin);
  g_free (self->launcher_label);
  g_free (self->teaser_title);
  g_free (self->teaser_fallback);
  g_free (self->dismiss_label);
  g_free (self->opener_title);
  g_free (self->token);
  g_free (self->state_dir);
  g_free (self->state_path);
  if (self->token_destroy != NULL)
    self->token_destroy (self->token_data);
  busymate_fu_state_clear (&self->stored);
  busymate_unread_state_clear (&self->state);
  busymate_opener_limits_free (self->limits);
  g_free (self->screen);
  busymate_opener_free (self->opener);
  busymate_opener_free (self->held_opener);
  busymate_opener_free (self->held_control);
  busymate_opener_free (self->pending_seed.opener);
  g_hash_table_unref (self->opener_cache);
  g_hash_table_unref (self->opener_cache_at);
  G_OBJECT_CLASS (busymate_followups_parent_class)->finalize (object);
}

static void
busymate_followups_class_init (BusymateFollowupsClass *klass)
{
  GObjectClass *object_class = G_OBJECT_CLASS (klass);

  object_class->set_property = busymate_followups_set_property;
  object_class->get_property = busymate_followups_get_property;
  object_class->dispose = busymate_followups_dispose;
  object_class->finalize = busymate_followups_finalize;

  properties[PROP_ASSISTANT] = g_param_spec_string ("assistant", NULL, "The assistant slug", NULL,
                                                    G_PARAM_READABLE | G_PARAM_STATIC_STRINGS);
  properties[PROP_LAUNCHER_LABEL] = g_param_spec_string ("launcher-label", NULL, "Accessible name of the launcher button", "Chat",
                                                         G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  properties[PROP_TEASER_TITLE] = g_param_spec_string ("teaser-title", NULL, "Small heading of the follow-up bubble", "New message",
                                                       G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  properties[PROP_TEASER_FALLBACK] = g_param_spec_string ("teaser-fallback", NULL, "Shown when the server sent no preview text",
                                                          "You have a new message", G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  properties[PROP_DISMISS_LABEL] = g_param_spec_string ("dismiss-label", NULL, "Accessible name of the close control", "Dismiss",
                                                        G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  properties[PROP_OPENER_TITLE] = g_param_spec_string ("opener-title", NULL, "Small heading above the opener bubbles", "Assistant",
                                                       G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  g_object_class_install_properties (object_class, N_PROPS, properties);

  /**
   * BusymateFollowups::unread-changed:
   * @self: the object
   * @unread: the new unread value (also emitted when the follow-up bubble was closed or opened)
   */
  signals[SIGNAL_UNREAD_CHANGED] = g_signal_new ("unread-changed", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST, 0,
                                                 NULL, NULL, NULL, G_TYPE_NONE, 1, BUSYMATE_TYPE_UNREAD);
  /**
   * BusymateFollowups::opener-changed:
   * @self: the object
   * @opener: (nullable): the opener to show, or %NULL when it went away
   */
  signals[SIGNAL_OPENER_CHANGED] = g_signal_new ("opener-changed", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST, 0,
                                                 NULL, NULL, NULL, G_TYPE_NONE, 1, BUSYMATE_TYPE_OPENER);
  /**
   * BusymateFollowups::open-chat-requested:
   * @self: the object
   *
   * The person clicked the launcher or a bubble: present your chat window.
   */
  signals[SIGNAL_OPEN_CHAT_REQUESTED] = g_signal_new ("open-chat-requested", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST,
                                                      0, NULL, NULL, NULL, G_TYPE_NONE, 0);
}

static void
busymate_followups_init (BusymateFollowups *self)
{
  self->launcher_label = g_strdup ("Chat");
  self->teaser_title = g_strdup ("New message");
  self->teaser_fallback = g_strdup ("You have a new message");
  self->dismiss_label = g_strdup ("Dismiss");
  self->opener_title = g_strdup ("Assistant");
  self->screen = g_strdup ("");
  self->openers_on = TRUE;      /* openers are on by default; set_openers (FALSE) opts out */
  self->pending_seed.reply = -1;
  self->window_width = -1;      /* not measured yet: a window property, kept across resets (a new visitor token resets openers) */
  busymate_fu_state_init (&self->stored);
  busymate_unread_state_init (&self->state, NULL);
  self->opener_cache = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, (GDestroyNotify) busymate_opener_free);
  self->opener_cache_at = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_free);
  self->session = g_object_new (SOUP_TYPE_SESSION, "timeout", REQUEST_TIMEOUT, NULL);   /* no cookie jar, no cache */
}
