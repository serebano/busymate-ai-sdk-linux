/* Busymate AI SDK for Linux — follow-ups and openers: the WebKit-free half.
 *
 * Everything that needs no UI, no WebKit and no network: the values the app shows, the checks every
 * page message and server answer must pass, the request bodies and addresses, the caps and the small
 * state file. Linked into the library and its unit tests. Port of BusymateUnread.swift and
 * BusymateOpener.swift of the iOS SDK (same checks, same wire).
 *
 * Wire (contract: .coordination/plans/openers/PLAN.md and followups-every-surface-contract.md):
 *   page -> app  window.webkit.messageHandlers.busymate.postMessage(obj)
 *                  support.chat.v1.unread   {n, t, at}
 *                  support.chat.v1.identity {v}
 *   app -> page  support.chat.v1.open
 *   POST /api/chat/unread          {a, v}
 *   GET  /api/openers/v1?a&p&l&r&s=linux&n[&v][&x]
 *   POST /api/openers/v1/event     {a, id, render, variant_id?, v?, s, p, e, i?, x?}
 */
#define BUSYMATE_COMPILATION
#include "busymate-followups-core-private.h"
#include "busymate-core-private.h"

#include <string.h>
#include <glib/gstdio.h>

#define WEEK_SECONDS (7.0 * 86400.0)
#define MAX_SHOWN 32
#define MAX_VISIT_ENTRIES 64

/* ── boxed values ───────────────────────────────────────────────────────── */

BusymateUnread *
busymate_unread_new (gint count, const char *preview, gint64 at)
{
  BusymateUnread *self = g_new0 (BusymateUnread, 1);

  self->count = MAX (0, count);
  self->preview = g_strdup (self->count > 0 && preview != NULL ? preview : "");
  self->at = self->count > 0 ? at : 0;
  return self;
}

BusymateUnread *
busymate_unread_copy (const BusymateUnread *self)
{
  return self == NULL ? NULL : busymate_unread_new (self->count, self->preview, self->at);
}

void
busymate_unread_free (BusymateUnread *self)
{
  if (self == NULL)
    return;
  g_free (self->preview);
  g_free (self);
}

gboolean
busymate_unread_equal (const BusymateUnread *a, const BusymateUnread *b)
{
  if (a == NULL || b == NULL)
    return a == b;
  return a->count == b->count && a->at == b->at && g_strcmp0 (a->preview, b->preview) == 0;
}

/**
 * busymate_unread_get_badge_text:
 * @self: an unread value
 *
 * Returns: (transfer full) (nullable): the badge text: the count, `99+` above 99, %NULL when nothing is unread
 */
char *
busymate_unread_get_badge_text (const BusymateUnread *self)
{
  if (self == NULL || self->count <= 0)
    return NULL;
  return self->count > 99 ? g_strdup ("99+") : g_strdup_printf ("%d", self->count);
}

G_DEFINE_BOXED_TYPE (BusymateUnread, busymate_unread, busymate_unread_copy, busymate_unread_free)

BusymateOpenerLimits *
busymate_opener_limits_new (gint per_visit, gint per_week, gint quiet_days_after_dismiss)
{
  BusymateOpenerLimits *self = g_new0 (BusymateOpenerLimits, 1);

  self->per_visit = MAX (0, per_visit);
  self->per_week = MAX (0, per_week);
  self->quiet_days_after_dismiss = MAX (0, quiet_days_after_dismiss);
  return self;
}

BusymateOpenerLimits *
busymate_opener_limits_copy (const BusymateOpenerLimits *self)
{
  return self == NULL ? NULL : busymate_opener_limits_new (self->per_visit, self->per_week, self->quiet_days_after_dismiss);
}

void
busymate_opener_limits_free (BusymateOpenerLimits *self)
{
  g_free (self);
}

G_DEFINE_BOXED_TYPE (BusymateOpenerLimits, busymate_opener_limits, busymate_opener_limits_copy, busymate_opener_limits_free)

static char **
strv_or_empty (char **value)
{
  return value != NULL ? g_strdupv (value) : g_new0 (char *, 1);
}

BusymateOpener *
busymate_opener_copy (const BusymateOpener *self)
{
  BusymateOpener *copy;

  if (self == NULL)
    return NULL;
  copy = g_new0 (BusymateOpener, 1);
  copy->id = g_strdup (self->id);
  copy->render = g_strdup (self->render);
  copy->variant_id = g_strdup (self->variant_id);
  copy->messages = strv_or_empty (self->messages);
  copy->quick_replies = strv_or_empty (self->quick_replies);
  copy->trigger_kind = self->trigger_kind;
  copy->trigger_value = self->trigger_value;
  copy->screen = g_strdup (self->screen != NULL ? self->screen : "");
  copy->limits = busymate_opener_limits_copy (self->limits);
  copy->followups_win = self->followups_win;
  copy->small_screen_badge_only = self->small_screen_badge_only;
  copy->is_test = self->is_test;
  copy->sound = self->sound;
  return copy;
}

void
busymate_opener_free (BusymateOpener *self)
{
  if (self == NULL)
    return;
  g_free (self->id);
  g_free (self->render);
  g_free (self->variant_id);
  g_strfreev (self->messages);
  g_strfreev (self->quick_replies);
  g_free (self->screen);
  busymate_opener_limits_free (self->limits);
  g_free (self);
}

gboolean
busymate_opener_equal (const BusymateOpener *a, const BusymateOpener *b)
{
  if (a == NULL || b == NULL)
    return a == b;
  return g_strcmp0 (a->id, b->id) == 0 && g_strcmp0 (a->render, b->render) == 0 &&
         g_strcmp0 (a->variant_id, b->variant_id) == 0 && g_strcmp0 (a->screen, b->screen) == 0 &&
         g_strv_equal ((const char * const *) a->messages, (const char * const *) b->messages) &&
         g_strv_equal ((const char * const *) a->quick_replies, (const char * const *) b->quick_replies) &&
         a->trigger_kind == b->trigger_kind && a->trigger_value == b->trigger_value &&
         a->is_test == b->is_test;
}

/**
 * busymate_opener_shows_bubbles:
 * @self: (nullable): an opener
 * @window_width: the window's width in logical pixels, or a negative value when not measured yet
 *
 * With the Console's "small screens: badge only" on, a window narrower than 480 px (the web embed's breakpoint)
 * shows the launcher badge only.
 *
 * Returns: %FALSE when the bubbles must stay hidden
 */
gboolean
busymate_opener_shows_bubbles (const BusymateOpener *self, gdouble window_width)
{
  if (self == NULL)
    return FALSE;
  return !self->small_screen_badge_only || window_width < 0 || window_width >= 480;
}

G_DEFINE_BOXED_TYPE (BusymateOpener, busymate_opener, busymate_opener_copy, busymate_opener_free)

/* ── small checks ───────────────────────────────────────────────────────── */

gboolean
busymate_fu_is_valid_token (const char *value)
{
  gsize length;

  if (value == NULL)
    return FALSE;
  length = strlen (value);
  if (length < 16 || length > 2048)
    return FALSE;
  for (gsize i = 0; i < length; i++)
    {
      char c = value[i];

      if (!(g_ascii_isalnum (c) || strchr ("._~+/=:-", c) != NULL))
        return FALSE;
    }
  return TRUE;
}

gboolean
busymate_fu_is_valid_assistant (const char *value)
{
  gsize length;

  if (value == NULL)
    return FALSE;
  length = strlen (value);
  if (length < 1 || length > 63)
    return FALSE;
  for (gsize i = 0; i < length; i++)
    {
      char c = value[i];
      gboolean edge = i == 0 || i == length - 1;

      if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || (!edge && c == '-')))
        return FALSE;
    }
  return TRUE;
}

gboolean
busymate_fu_is_valid_host_app_id (const char *value)
{
  gsize length;

  if (value == NULL)
    return FALSE;
  length = strlen (value);
  if (length < 2 || length > 128 || !g_ascii_isalpha (value[0]))
    return FALSE;
  for (gsize i = 1; i < length; i++)
    if (!(g_ascii_isalnum (value[i]) || value[i] == '.' || value[i] == '_' || value[i] == '-'))
      return FALSE;
  return TRUE;
}

static gboolean
is_valid_id (const char *value)
{
  gsize length = value != NULL ? strlen (value) : 0;

  if (length < 1 || length > 64)
    return FALSE;
  for (gsize i = 0; i < length; i++)
    if (!(g_ascii_isalnum (value[i]) || value[i] == '_' || value[i] == '-'))
      return FALSE;
  return TRUE;
}

/* One line, no control characters, trimmed, at most max_chars characters; reads at most read_chars characters. */
static char *
clean_text (const char *text, gint max_chars, gint read_chars)
{
  GString *flat = g_string_new (NULL);
  const char *p = text;
  char *stripped;

  for (gint i = 0; i < read_chars && *p != '\0'; i++, p = g_utf8_next_char (p))
    {
      gunichar c = g_utf8_get_char (p);

      if (g_unichar_iscntrl (c) || c == 0x2028 || c == 0x2029)
        g_string_append_c (flat, ' ');
      else
        g_string_append_unichar (flat, c);
    }
  stripped = g_strstrip (g_string_free (flat, FALSE));
  if (g_utf8_strlen (stripped, -1) > max_chars)
    *g_utf8_offset_to_pointer (stripped, max_chars) = '\0';
  return stripped;
}

static gboolean
node_integer (JsonNode *node, gint64 *out)
{
  GType type;

  if (node == NULL || json_node_get_node_type (node) != JSON_NODE_VALUE)
    return FALSE;
  type = json_node_get_value_type (node);
  if (type == G_TYPE_INT64)
    {
      *out = json_node_get_int (node);
      return TRUE;
    }
  if (type == G_TYPE_DOUBLE)
    {
      gdouble d = json_node_get_double (node);

      /* finite, integral, below 1e15 (no <math.h>: the introspection scanner reads this file) */
      if (!(d - d == 0.0) || d >= 1e15 || d <= -1e15 || (gdouble) (gint64) d != d)
        return FALSE;
      *out = (gint64) d;
      return TRUE;
    }
  return FALSE;   /* booleans, strings */
}

static gboolean
node_number (JsonNode *node, gdouble *out)
{
  GType type;

  if (node == NULL || json_node_get_node_type (node) != JSON_NODE_VALUE)
    return FALSE;
  type = json_node_get_value_type (node);
  if (type == G_TYPE_INT64)
    *out = (gdouble) json_node_get_int (node);
  else if (type == G_TYPE_DOUBLE)
    *out = json_node_get_double (node);
  else
    return FALSE;
  return *out - *out == 0.0;   /* finite */
}

static const char *
node_string (JsonNode *node)
{
  if (node == NULL || json_node_get_node_type (node) != JSON_NODE_VALUE || json_node_get_value_type (node) != G_TYPE_STRING)
    return NULL;
  return json_node_get_string (node);
}

static gboolean
node_bool (JsonObject *object, const char *name, gboolean fallback)
{
  JsonNode *node = object != NULL ? json_object_get_member (object, name) : NULL;

  if (node != NULL && json_node_get_node_type (node) == JSON_NODE_VALUE && json_node_get_value_type (node) == G_TYPE_BOOLEAN)
    return json_node_get_boolean (node);
  return fallback;
}

static JsonObject *
parse_object (JsonParser *parser, const char *json, gsize length)
{
  JsonNode *root;

  if (json == NULL || !json_parser_load_from_data (parser, json, (gssize) length, NULL))
    return NULL;
  root = json_parser_get_root (parser);
  if (root == NULL || json_node_get_node_type (root) != JSON_NODE_OBJECT)
    return NULL;
  return json_node_get_object (root);
}

/* ── chat page messages ─────────────────────────────────────────────────── */

void
busymate_chat_message_clear (BusymateChatMessage *message)
{
  g_clear_pointer (&message->unread, busymate_unread_free);
  g_clear_pointer (&message->token, g_free);
}

static BusymateUnread *
unread_from_object (JsonObject *object)
{
  gint64 count = 0;
  JsonNode *t = json_object_get_member (object, "t");
  JsonNode *at_node = json_object_get_member (object, "at");
  g_autofree char *preview = NULL;
  gint64 at = 0;

  if (!node_integer (json_object_get_member (object, "n"), &count) || count < 0 || count > BUSYMATE_FU_MAX_UNREAD)
    return NULL;
  if (t != NULL && !json_node_is_null (t))
    {
      const char *text = node_string (t);

      if (text == NULL)
        return NULL;
      preview = clean_text (text, BUSYMATE_FU_MAX_PREVIEW, 512);
    }
  if (at_node != NULL && !json_node_is_null (at_node))
    {
      const char *text = node_string (at_node);
      g_autoptr(GDateTime) date = NULL;

      if (text == NULL || strlen (text) > 40)
        return NULL;
      date = g_date_time_new_from_iso8601 (text, NULL);
      if (date == NULL)
        return NULL;
      at = g_date_time_to_unix (date);
    }
  return busymate_unread_new ((gint) count, preview, at);
}

gboolean
busymate_chat_message_parse_object (JsonObject *object, BusymateChatMessage *out)
{
  const char *type;

  memset (out, 0, sizeof *out);
  if (object == NULL || json_object_get_size (object) > 8)
    return FALSE;
  type = node_string (json_object_get_member (object, "type"));
  if (type == NULL)
    return FALSE;
  if (g_str_equal (type, "support.chat.v1.unread"))
    {
      out->unread = unread_from_object (object);
      out->type = BUSYMATE_CHAT_MESSAGE_UNREAD;
      return out->unread != NULL;
    }
  if (g_str_equal (type, "support.chat.v1.identity"))
    {
      const char *token = node_string (json_object_get_member (object, "v"));

      if (!busymate_fu_is_valid_token (token))
        return FALSE;
      out->type = BUSYMATE_CHAT_MESSAGE_IDENTITY;
      out->token = g_strdup (token);
      return TRUE;
    }
  return FALSE;
}

gboolean
busymate_chat_message_parse (const char *json, gsize length, BusymateChatMessage *out)
{
  g_autoptr(JsonParser) parser = json_parser_new ();

  memset (out, 0, sizeof *out);
  if (json == NULL || length == 0 || length > BUSYMATE_FU_MAX_MESSAGE_BYTES)
    return FALSE;
  return busymate_chat_message_parse_object (parse_object (parser, json, length), out);
}

/* ── origins ────────────────────────────────────────────────────────────── */

char **
busymate_fu_allowed_origins (const char *assistant, const char *chat_uri, const char * const *extra)
{
  g_autoptr(GPtrArray) list = g_ptr_array_new_with_free_func (g_free);
  g_autofree char *chat = chat_uri != NULL ? busymate_origin_of_uri (chat_uri) : NULL;
  g_autoptr(GPtrArray) candidates = g_ptr_array_new ();

  g_ptr_array_add (candidates, g_strdup ("https://busymate.ai"));
  if (busymate_fu_is_valid_assistant (assistant))
    g_ptr_array_add (candidates, g_strdup_printf ("https://%s.busymate.ai", assistant));
  for (gsize i = 0; extra != NULL && extra[i] != NULL; i++)
    g_ptr_array_add (candidates, busymate_normalize_origin (extra[i]));
  if (chat != NULL)
    g_ptr_array_add (candidates, g_strdup (chat));
  for (guint i = 0; i < candidates->len; i++)
    {
      char *value = candidates->pdata[i];
      gboolean duplicate = FALSE;

      for (guint j = 0; value != NULL && j < list->len; j++)
        duplicate |= g_str_equal (list->pdata[j], value);
      if (value == NULL || duplicate)
        g_free (value);
      else
        g_ptr_array_add (list, value);
    }
  g_ptr_array_add (list, NULL);
  return (char **) g_ptr_array_free (g_steal_pointer (&list), FALSE);
}

/* ── unread request / answer ────────────────────────────────────────────── */

char *
busymate_fu_unread_uri (const char *origin)
{
  g_autofree char *base = busymate_normalize_origin (origin);

  return base != NULL ? g_strconcat (base, "/api/chat/unread", NULL) : NULL;
}

static char *
generate (JsonBuilder *builder)
{
  g_autoptr(JsonGenerator) generator = json_generator_new ();
  g_autoptr(JsonNode) root = json_builder_get_root (builder);

  json_generator_set_root (generator, root);
  return json_generator_to_data (generator, NULL);
}

char *
busymate_fu_unread_body (const char *assistant, const char *token)
{
  g_autoptr(JsonBuilder) builder = NULL;

  if (!busymate_fu_is_valid_assistant (assistant) || !busymate_fu_is_valid_token (token))
    return NULL;
  builder = json_builder_new ();
  json_builder_begin_object (builder);
  json_builder_set_member_name (builder, "a");
  json_builder_add_string_value (builder, assistant);
  json_builder_set_member_name (builder, "v");
  json_builder_add_string_value (builder, token);
  json_builder_end_object (builder);
  return generate (builder);
}

gboolean
busymate_fu_unread_answer (guint status, const char *body, gsize length, BusymateUnread **out)
{
  g_autoptr(JsonParser) parser = json_parser_new ();
  JsonObject *object;

  *out = NULL;
  if (status == 204)
    {
      *out = busymate_unread_new (0, "", 0);
      return TRUE;
    }
  if (status != 200 || body == NULL || length > 4096)
    return FALSE;
  object = parse_object (parser, body, length);
  if (object == NULL)
    return FALSE;
  *out = unread_from_object (object);
  return *out != NULL;
}

/* ── unread state ───────────────────────────────────────────────────────── */

char *
busymate_unread_key (const BusymateUnread *unread)
{
  if (unread->at != 0)
    return g_strdup_printf ("%" G_GINT64_FORMAT "|%s", unread->at, unread->preview);
  return g_strdup_printf ("-|%s", unread->preview);
}

void
busymate_unread_state_init (BusymateUnreadState *state, const char *dismissed_key)
{
  state->unread = busymate_unread_new (0, "", 0);
  state->dismissed_key = g_strdup (dismissed_key);
}

void
busymate_unread_state_clear (BusymateUnreadState *state)
{
  g_clear_pointer (&state->unread, busymate_unread_free);
  g_clear_pointer (&state->dismissed_key, g_free);
}

gboolean
busymate_unread_state_apply (BusymateUnreadState *state, const BusymateUnread *value)
{
  /* A bare count (no text, no time) for the count we already show adds nothing: keep the preview we have. */
  if (value->count == state->unread->count && value->preview[0] == '\0' && value->at == 0)
    return FALSE;
  if (busymate_unread_equal (value, state->unread))
    return FALSE;
  busymate_unread_free (state->unread);
  state->unread = busymate_unread_copy (value);
  if (value->count == 0)
    g_clear_pointer (&state->dismissed_key, g_free);
  return TRUE;
}

void
busymate_unread_state_dismiss (BusymateUnreadState *state)
{
  if (state->unread->count > 0)
    {
      g_free (state->dismissed_key);
      state->dismissed_key = busymate_unread_key (state->unread);
    }
}

BusymateUnread *
busymate_unread_state_teaser (const BusymateUnreadState *state)
{
  g_autofree char *key = NULL;

  if (state->unread->count <= 0)
    return NULL;
  key = busymate_unread_key (state->unread);
  return g_strcmp0 (key, state->dismissed_key) == 0 ? NULL : busymate_unread_copy (state->unread);
}

/* ── openers: the answer ────────────────────────────────────────────────── */

static char **
clean_list (JsonArray *array, gint max_count, gint max_len)
{
  g_autoptr(GStrvBuilder) builder = g_strv_builder_new ();
  guint count = 0;
  guint n = array != NULL ? json_array_get_length (array) : 0;

  for (guint i = 0; i < n && i < (guint) max_count * 2 && count < (guint) max_count; i++)
    {
      const char *text = node_string (json_array_get_element (array, i));
      g_autofree char *clean = NULL;

      if (text == NULL)
        continue;
      clean = clean_text (text, max_len, max_len * 2);
      if (clean[0] == '\0')
        continue;
      g_strv_builder_add (builder, clean);
      count++;
    }
  return g_strv_builder_end (builder);
}

static gint
cap_count (JsonObject *caps, const char *name, gint fallback)
{
  gdouble value;

  if (caps == NULL || !node_number (json_object_get_member (caps, name), &value) || value < 0)
    return fallback;
  return (gint) MIN (100000.0, value);
}

BusymateOpener *
busymate_opener_parse (const char *json, gsize length, const char *screen)
{
  g_autoptr(JsonParser) parser = json_parser_new ();
  JsonObject *object;
  const char *id, *render, *variant = NULL;
  JsonNode *variant_node, *messages_node, *trigger_node, *caps_node, *replies_node;
  JsonObject *caps = NULL;
  BusymateOpener *opener;
  g_auto(GStrv) messages = NULL;
  g_auto(GStrv) replies = NULL;
  BusymateTriggerKind kind = BUSYMATE_TRIGGER_DELAY;
  gint seconds = 0;

  if (json == NULL || length > BUSYMATE_OPENER_MAX_BYTES)
    return NULL;
  object = parse_object (parser, json, length);
  if (object == NULL)
    return NULL;
  id = node_string (json_object_get_member (object, "id"));
  render = node_string (json_object_get_member (object, "render"));
  if (!is_valid_id (id) || !is_valid_id (render))
    return NULL;
  variant_node = json_object_get_member (object, "variant_id");
  if (variant_node != NULL && !json_node_is_null (variant_node))
    {
      variant = node_string (variant_node);
      if (!is_valid_id (variant))
        return NULL;
    }
  messages_node = json_object_get_member (object, "messages");
  if (messages_node == NULL || json_node_get_node_type (messages_node) != JSON_NODE_ARRAY)
    return NULL;
  messages = clean_list (json_node_get_array (messages_node), BUSYMATE_OPENER_MAX_MESSAGES, BUSYMATE_OPENER_MAX_MESSAGE_LEN);
  if (messages[0] == NULL)
    return NULL;
  replies_node = json_object_get_member (object, "replies");
  replies = clean_list (replies_node != NULL && json_node_get_node_type (replies_node) == JSON_NODE_ARRAY
                          ? json_node_get_array (replies_node) : NULL,
                        BUSYMATE_OPENER_MAX_REPLIES, BUSYMATE_OPENER_MAX_REPLY_LEN);
  trigger_node = json_object_get_member (object, "trigger");
  if (trigger_node != NULL && json_node_get_node_type (trigger_node) == JSON_NODE_OBJECT)
    {
      JsonObject *trigger = json_node_get_object (trigger_node);
      const char *name = node_string (json_object_get_member (trigger, "kind"));
      gdouble value;

      if (name == NULL)
        return NULL;
      if (g_str_equal (name, "delay"))
        kind = BUSYMATE_TRIGGER_DELAY;
      else if (g_str_equal (name, "scroll"))
        kind = BUSYMATE_TRIGGER_SCROLL;
      else if (g_str_equal (name, "exit"))
        kind = BUSYMATE_TRIGGER_EXIT;
      else
        return NULL;
      if (node_number (json_object_get_member (trigger, "value"), &value))
        seconds = (gint) (CLAMP (value, 0.0, 60.0) + 0.5);
    }
  caps_node = json_object_get_member (object, "caps");
  if (caps_node != NULL && json_node_get_node_type (caps_node) == JSON_NODE_OBJECT)
    caps = json_node_get_object (caps_node);

  opener = g_new0 (BusymateOpener, 1);
  opener->id = g_strdup (id);
  opener->render = g_strdup (render);
  opener->variant_id = g_strdup (variant);
  opener->messages = g_steal_pointer (&messages);
  opener->quick_replies = g_steal_pointer (&replies);
  opener->trigger_kind = kind;
  opener->trigger_value = seconds;
  opener->screen = g_strdup (screen != NULL ? screen : "");
  if (caps != NULL)
    opener->limits = busymate_opener_limits_new (cap_count (caps, "per_visit", 1), cap_count (caps, "per_week", 3),
                                                 cap_count (caps, "quiet_days", 7));
  opener->followups_win = node_bool (caps, "followups_win", TRUE);
  opener->small_screen_badge_only = node_bool (caps, "small_screen_badge_only", FALSE);
  opener->is_test = node_bool (object, "test", FALSE);
  opener->sound = node_bool (caps, "sound", FALSE);
  return opener;
}

/* ── openers: keys, requests, seeds ─────────────────────────────────────── */

char *
busymate_fu_screen_normalize (const char *raw)
{
  g_autofree char *trimmed = raw != NULL ? g_strstrip (g_strdup (raw)) : NULL;

  if (trimmed == NULL || trimmed[0] == '\0' || strlen (trimmed) > BUSYMATE_OPENER_MAX_SCREEN_LEN)
    return g_strdup ("");
  for (const char *p = trimmed; *p != '\0'; p++)
    if (!(g_ascii_isalnum (*p) || strchr (" _./:-", *p) != NULL))
      return g_strdup ("");
  return g_steal_pointer (&trimmed);
}

char *
busymate_fu_page_key (const char *screen)
{
  if (screen[0] == '/' || g_str_has_prefix (screen, "screen:"))
    return g_strdup (screen);
  return g_strconcat ("screen:", screen, NULL);
}

char *
busymate_fu_locale_normalize (const char *raw)
{
  g_auto(GStrv) parts = NULL;
  guint n;

  if (raw == NULL || raw[0] == '\0')
    return g_strdup ("en");
  parts = g_strsplit (raw, "-", -1);
  n = g_strv_length (parts);
  if (n < 1 || n > 3)
    return g_strdup ("en");
  for (guint i = 0; i < n; i++)
    {
      gsize length = strlen (parts[i]);

      if (i == 0 ? (length < 2 || length > 3) : (length < 2 || length > 8))
        return g_strdup ("en");
      for (gsize j = 0; j < length; j++)
        if (i == 0 ? !g_ascii_isalpha (parts[i][j]) : !g_ascii_isalnum (parts[i][j]))
          return g_strdup ("en");
    }
  return g_strdup (raw);
}

static void
add_item (GString *query, const char *name, const char *value)
{
  g_autofree char *escaped = g_uri_escape_string (value, NULL, FALSE);

  if (query->len > 0)
    g_string_append_c (query, '&');
  g_string_append_printf (query, "%s=%s", name, escaped);
}

char *
busymate_fu_opener_get_uri (const char *origin, const char *assistant, const char *screen, const char *locale,
                            gboolean returning, const char *token, gboolean testing, gint visits)
{
  g_autofree char *base = busymate_normalize_origin (origin);
  g_autofree char *page = busymate_fu_screen_normalize (screen);
  g_autofree char *key = NULL;
  g_autofree char *lang = NULL;
  g_autofree char *count = NULL;
  g_autofree char *rendered = NULL;
  GString *query;

  if (base == NULL || page[0] == '\0' || !busymate_fu_is_valid_assistant (assistant))
    return NULL;
  key = busymate_fu_page_key (page);
  lang = busymate_fu_locale_normalize (locale);
  count = g_strdup_printf ("%d", CLAMP (visits, 1, 1000000));
  query = g_string_new (NULL);
  add_item (query, "a", assistant);
  add_item (query, "p", key);
  add_item (query, "l", lang);
  add_item (query, "r", returning ? "1" : "0");
  add_item (query, "s", BUSYMATE_FOLLOWUPS_PLATFORM);
  add_item (query, "n", count);
  if (token != NULL && busymate_fu_is_valid_token (token))
    add_item (query, "v", token);
  if (testing)
    add_item (query, "x", "1");
  rendered = g_string_free (query, FALSE);
  return g_strdup_printf ("%s/api/openers/v1?%s", base, rendered);
}

char *
busymate_fu_opener_event_uri (const char *origin)
{
  g_autofree char *base = busymate_normalize_origin (origin);

  return base != NULL ? g_strconcat (base, "/api/openers/v1/event", NULL) : NULL;
}

static const char *
event_name (BusymateOpenerEvent event)
{
  switch (event)
    {
    case BUSYMATE_OPENER_EVENT_SHOWN: return "shown";
    case BUSYMATE_OPENER_EVENT_TAPPED:
    case BUSYMATE_OPENER_EVENT_REPLIED: return "tapped";   /* the server alone records an accepted reply */
    case BUSYMATE_OPENER_EVENT_DISMISSED: return "dismissed";
    case BUSYMATE_OPENER_EVENT_HELD: return "held";
    default: return "shown";
    }
}

char *
busymate_fu_opener_event_body (BusymateOpenerEvent event, const BusymateOpener *opener, const char *assistant,
                               const char *token, gint reply_index)
{
  g_autoptr(JsonBuilder) builder = NULL;
  g_autofree char *page = NULL;

  if (!busymate_fu_is_valid_assistant (assistant))
    return NULL;
  page = busymate_fu_page_key (opener->screen);
  builder = json_builder_new ();
  json_builder_begin_object (builder);
  json_builder_set_member_name (builder, "a");
  json_builder_add_string_value (builder, assistant);
  json_builder_set_member_name (builder, "id");
  json_builder_add_string_value (builder, opener->id);
  if (event != BUSYMATE_OPENER_EVENT_HELD)
    {
      json_builder_set_member_name (builder, "render");
      json_builder_add_string_value (builder, opener->render);
    }
  json_builder_set_member_name (builder, "s");
  json_builder_add_string_value (builder, BUSYMATE_FOLLOWUPS_PLATFORM);
  json_builder_set_member_name (builder, "p");
  json_builder_add_string_value (builder, page);
  json_builder_set_member_name (builder, "e");
  json_builder_add_string_value (builder, event_name (event));
  if (event == BUSYMATE_OPENER_EVENT_TAPPED || event == BUSYMATE_OPENER_EVENT_REPLIED)
    {
      json_builder_set_member_name (builder, "i");
      json_builder_add_int_value (builder, reply_index);
    }
  if (opener->is_test)
    {
      json_builder_set_member_name (builder, "x");
      json_builder_add_int_value (builder, 1);
    }
  if (opener->variant_id != NULL)
    {
      json_builder_set_member_name (builder, "variant_id");
      json_builder_add_string_value (builder, opener->variant_id);
    }
  if (token != NULL && busymate_fu_is_valid_token (token))
    {
      json_builder_set_member_name (builder, "v");
      json_builder_add_string_value (builder, token);
    }
  json_builder_end_object (builder);
  return generate (builder);
}

BusymateOpener *
busymate_fu_holdout (const char *header, const char *screen, gboolean testing)
{
  g_auto(GStrv) parts = NULL;
  BusymateOpener *opener;

  if (header == NULL)
    return NULL;
  parts = g_strsplit (header, ".", -1);
  if (g_strv_length (parts) != 2 || !g_uuid_string_is_valid (parts[0]) || !g_uuid_string_is_valid (parts[1]))
    return NULL;
  opener = g_new0 (BusymateOpener, 1);
  opener->id = g_strdup (parts[0]);
  opener->render = g_strdup ("");
  opener->variant_id = g_strdup (parts[1]);
  opener->messages = g_new0 (char *, 1);
  opener->quick_replies = g_new0 (char *, 1);
  opener->screen = g_strdup (screen != NULL ? screen : "");
  opener->followups_win = TRUE;
  opener->is_test = testing;
  return opener;
}

gboolean
busymate_fu_opener_cacheable (const char *body, gsize length, const char *cache_control)
{
  g_autoptr(JsonParser) parser = json_parser_new ();
  g_auto(GStrv) directives = NULL;
  g_autofree char *lower = g_ascii_strdown (cache_control != NULL ? cache_control : "", -1);
  JsonObject *object;

  directives = g_strsplit (lower, ",", -1);
  for (gsize i = 0; directives[i] != NULL; i++)
    {
      g_auto(GStrv) pair = g_strsplit (directives[i], "=", 2);
      g_autofree char *name = g_strstrip (g_strdup (pair[0] != NULL ? pair[0] : ""));

      if (g_str_equal (name, "private") || g_str_equal (name, "no-store"))
        return FALSE;
    }
  object = parse_object (parser, body, length);
  return !(object != NULL && node_bool (object, "private", FALSE));
}

/* Rebuild `base` without the query items named in `drop`, then add `add` ("name=escaped-value"). */
static char *
rewrite_query (const char *base, const char * const *drop, GPtrArray *add)
{
  g_autofree char *copy = g_strdup (base);
  char *fragment = strchr (copy, '#');
  char *query;
  GString *out;
  g_auto(GStrv) items = NULL;
  g_autofree char *fragment_text = NULL;
  gboolean first = TRUE;

  if (fragment != NULL)
    {
      fragment_text = g_strdup (fragment);
      *fragment = '\0';
    }
  query = strchr (copy, '?');
  out = g_string_new (NULL);
  if (query != NULL)
    {
      *query++ = '\0';
      items = g_strsplit (query, "&", -1);
    }
  g_string_append (out, copy);
  for (gsize i = 0; items != NULL && items[i] != NULL; i++)
    {
      g_autofree char *name = NULL;
      char *eq = strchr (items[i], '=');
      gboolean dropped = FALSE;

      if (items[i][0] == '\0')
        continue;
      name = eq != NULL ? g_strndup (items[i], (gsize) (eq - items[i])) : g_strdup (items[i]);
      for (gsize j = 0; drop[j] != NULL; j++)
        dropped |= g_str_equal (name, drop[j]);
      if (dropped)
        continue;
      g_string_append_c (out, first ? '?' : '&');
      first = FALSE;
      g_string_append (out, items[i]);
    }
  for (guint i = 0; i < add->len; i++)
    {
      g_string_append_c (out, first ? '?' : '&');
      first = FALSE;
      g_string_append (out, (const char *) add->pdata[i]);
    }
  if (fragment_text != NULL)
    g_string_append (out, fragment_text);
  return g_string_free (out, FALSE);
}

static char *
item (const char *name, const char *value)
{
  g_autofree char *escaped = g_uri_escape_string (value, NULL, FALSE);

  return g_strdup_printf ("%s=%s", name, escaped);
}

static gboolean
is_valid_sdk_version (const char *value)
{
  gsize length = value != NULL ? strlen (value) : 0;

  if (length < 1 || length > 32)
    return FALSE;
  for (gsize i = 0; i < length; i++)
    if (!(g_ascii_isalnum (value[i]) || value[i] == '.' || value[i] == '+' || value[i] == '-'))
      return FALSE;
  return TRUE;
}

char *
busymate_fu_launch_uri (const char *base, const char *sdk_version, const char *host_app_id)
{
  const char *drop[] = { "sdkVersion", "hostAppId", NULL };
  g_autoptr(GPtrArray) add = g_ptr_array_new_with_free_func (g_free);

  if (is_valid_sdk_version (sdk_version))
    g_ptr_array_add (add, item ("sdkVersion", sdk_version));
  if (host_app_id != NULL && busymate_fu_is_valid_host_app_id (host_app_id))
    g_ptr_array_add (add, item ("hostAppId", host_app_id));
  return rewrite_query (base, drop, add);
}

char *
busymate_fu_seed_uri (const char *base, const BusymateOpener *opener, gint reply)
{
  const char *drop[] = { "opener", "reply", "opener_variant", "opener_page", "opener_surface", "opener_test", NULL };
  g_autoptr(GPtrArray) add = g_ptr_array_new_with_free_func (g_free);
  g_autofree char *seed = g_strdup_printf ("%s.%s", opener->id, opener->render);

  g_ptr_array_add (add, item ("opener", seed));
  if (reply >= 0 && opener->quick_replies != NULL && (guint) reply < g_strv_length (opener->quick_replies))
    {
      g_autofree char *index = g_strdup_printf ("%d", reply);

      g_ptr_array_add (add, item ("reply", index));
    }
  if (opener->variant_id != NULL)
    g_ptr_array_add (add, item ("opener_variant", opener->variant_id));
  if (opener->screen != NULL && opener->screen[0] != '\0')
    {
      g_autofree char *page = busymate_fu_page_key (opener->screen);

      g_ptr_array_add (add, item ("opener_page", page));
    }
  /* The SDK pins channel=desktop_sdk, so the frame needs the surface to seed (POST /api/openers/v1/seed?s=). */
  g_ptr_array_add (add, item ("opener_surface", "linux"));
  if (opener->is_test)
    g_ptr_array_add (add, g_strdup ("opener_test=1"));
  return rewrite_query (base, drop, add);
}

char *
busymate_fu_held_uri (const char *base, const BusymateOpener *control)
{
  const char *drop[] = { "opener_held", "opener_page", "opener_surface", "opener_test", NULL };
  g_autoptr(GPtrArray) add = g_ptr_array_new_with_free_func (g_free);
  g_autofree char *mark = g_strdup_printf ("%s.%s", control->id, control->variant_id != NULL ? control->variant_id : "");
  g_autofree char *page = busymate_fu_page_key (control->screen != NULL ? control->screen : "");

  g_ptr_array_add (add, item ("opener_held", mark));
  g_ptr_array_add (add, item ("opener_page", page));
  g_ptr_array_add (add, item ("opener_surface", "linux"));
  if (control->is_test)
    g_ptr_array_add (add, g_strdup ("opener_test=1"));
  return rewrite_query (base, drop, add);
}

/* ── caps ───────────────────────────────────────────────────────────────── */

void
busymate_opener_caps_init (BusymateOpenerCaps *caps)
{
  caps->shown = g_array_new (FALSE, FALSE, sizeof (gdouble));
  caps->dismissed_at = 0;
  caps->visit_count = 0;
}

void
busymate_opener_caps_clear (BusymateOpenerCaps *caps)
{
  g_clear_pointer (&caps->shown, g_array_unref);
}

void
busymate_opener_caps_reset (BusymateOpenerCaps *caps)
{
  g_array_set_size (caps->shown, 0);
  caps->dismissed_at = 0;
}

gboolean
busymate_opener_caps_has_history (const BusymateOpenerCaps *caps)
{
  return caps->shown->len > 0 || caps->dismissed_at != 0;
}

gboolean
busymate_opener_caps_allows (const BusymateOpenerCaps *caps, gdouble now, const BusymateOpenerLimits *limits)
{
  gint in_week = 0;

  if (caps->visit_count >= limits->per_visit)
    return FALSE;
  for (guint i = 0; i < caps->shown->len; i++)
    if (now - g_array_index (caps->shown, gdouble, i) < WEEK_SECONDS)
      in_week++;
  if (in_week >= limits->per_week)
    return FALSE;
  if (caps->dismissed_at != 0 && now - caps->dismissed_at < limits->quiet_days_after_dismiss * 86400.0)
    return FALSE;
  return TRUE;
}

void
busymate_opener_caps_record_shown (BusymateOpenerCaps *caps, gdouble now)
{
  guint keep = 0;

  caps->visit_count++;
  for (guint i = 0; i < caps->shown->len; i++)
    {
      gdouble value = g_array_index (caps->shown, gdouble, i);

      if (now - value < WEEK_SECONDS)
        g_array_index (caps->shown, gdouble, keep++) = value;
    }
  g_array_set_size (caps->shown, keep);
  g_array_append_val (caps->shown, now);
}

void
busymate_opener_caps_record_dismissed (BusymateOpenerCaps *caps, gdouble now)
{
  caps->dismissed_at = now;
}

/* ── the small state file ───────────────────────────────────────────────── */

void
busymate_fu_state_init (BusymateFollowupsState *state)
{
  busymate_opener_caps_init (&state->caps);
  state->dismissed_key = NULL;
  state->visits = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
}

void
busymate_fu_state_clear (BusymateFollowupsState *state)
{
  busymate_opener_caps_clear (&state->caps);
  g_clear_pointer (&state->dismissed_key, g_free);
  g_clear_pointer (&state->visits, g_hash_table_unref);
}

char *
busymate_fu_state_path (const char *directory, const char *assistant)
{
  g_autofree char *name = NULL;

  if (!busymate_fu_is_valid_assistant (assistant))
    return NULL;
  name = g_strdup_printf ("followups-%s.json", assistant);
  return g_build_filename (directory, name, NULL);
}

void
busymate_fu_state_load (BusymateFollowupsState *state, const char *path)
{
  g_autoptr(JsonParser) parser = json_parser_new ();
  g_autofree char *contents = NULL;
  gsize length = 0;
  JsonObject *object;
  JsonNode *node;
  gdouble dismissed;
  const char *teaser;

  busymate_opener_caps_reset (&state->caps);
  g_clear_pointer (&state->dismissed_key, g_free);
  g_hash_table_remove_all (state->visits);
  if (path == NULL || !g_file_get_contents (path, &contents, &length, NULL) || length > 64 * 1024)
    return;
  object = parse_object (parser, contents, length);
  if (object == NULL)
    return;
  node = json_object_get_member (object, "shown");
  if (node != NULL && json_node_get_node_type (node) == JSON_NODE_ARRAY)
    {
      JsonArray *array = json_node_get_array (node);
      guint n = json_array_get_length (array);

      for (guint i = n > MAX_SHOWN ? n - MAX_SHOWN : 0; i < n; i++)
        {
          gdouble value;

          if (node_number (json_array_get_element (array, i), &value))
            g_array_append_val (state->caps.shown, value);
        }
    }
  if (node_number (json_object_get_member (object, "dismissed"), &dismissed))
    state->caps.dismissed_at = dismissed;
  teaser = node_string (json_object_get_member (object, "teaser"));
  if (teaser != NULL && strlen (teaser) < 1024)
    state->dismissed_key = g_strdup (teaser);
  node = json_object_get_member (object, "visits");
  if (node != NULL && json_node_get_node_type (node) == JSON_NODE_OBJECT)
    {
      JsonObject *visits = json_node_get_object (node);
      g_autoptr(GList) names = json_object_get_members (visits);

      for (GList *l = names; l != NULL && g_hash_table_size (state->visits) < MAX_VISIT_ENTRIES; l = l->next)
        {
          gint64 count;
          const char *name = l->data;

          if (strlen (name) <= 140 && node_integer (json_object_get_member (visits, name), &count) && count > 0)
            g_hash_table_replace (state->visits, g_strdup (name), GINT_TO_POINTER ((gint) MIN (count, 1000000)));
        }
    }
}

gboolean
busymate_fu_state_save (const BusymateFollowupsState *state, const char *path)
{
  g_autoptr(JsonBuilder) builder = json_builder_new ();
  g_autofree char *data = NULL;
  g_autofree char *dir = NULL;
  GHashTableIter iter;
  gpointer key, value;
  g_autoptr(GError) error = NULL;

  if (path == NULL)
    return FALSE;
  json_builder_begin_object (builder);
  json_builder_set_member_name (builder, "v");
  json_builder_add_int_value (builder, 1);
  json_builder_set_member_name (builder, "shown");
  json_builder_begin_array (builder);
  for (guint i = 0; i < state->caps.shown->len; i++)
    json_builder_add_double_value (builder, g_array_index (state->caps.shown, gdouble, i));
  json_builder_end_array (builder);
  if (state->caps.dismissed_at != 0)
    {
      json_builder_set_member_name (builder, "dismissed");
      json_builder_add_double_value (builder, state->caps.dismissed_at);
    }
  if (state->dismissed_key != NULL)
    {
      json_builder_set_member_name (builder, "teaser");
      json_builder_add_string_value (builder, state->dismissed_key);
    }
  json_builder_set_member_name (builder, "visits");
  json_builder_begin_object (builder);
  g_hash_table_iter_init (&iter, state->visits);
  while (g_hash_table_iter_next (&iter, &key, &value))
    {
      json_builder_set_member_name (builder, key);
      json_builder_add_int_value (builder, GPOINTER_TO_INT (value));
    }
  json_builder_end_object (builder);
  json_builder_end_object (builder);
  data = generate (builder);
  dir = g_path_get_dirname (path);
  g_mkdir_with_parents (dir, 0700);
  if (!g_file_set_contents_full (path, data, -1, G_FILE_SET_CONTENTS_CONSISTENT, 0600, &error))
    {
      g_debug ("could not save follow-ups state: %s", error->message);
      return FALSE;
    }
  return TRUE;
}
