/* Unit tests for the WebKit-free half of follow-ups and openers: the checks every page message and server
 * answer must pass, the requests, the caps, the seeded chat address and the small state file.
 * Port of the iOS BusymateUnreadTests / BusymateOpenerTests. No display needed.
 */
#define BUSYMATE_COMPILATION
#include "busymate-followups-core-private.h"
#include "busymate-core-private.h"

#include <string.h>
#include <glib/gstdio.h>

static const char TOKEN[] = "v1.eyJ0IjoiYWNtZSJ9.c2lnbmF0dXJlLXNpZ25hdHVyZQ";

static gboolean
parse (const char *json, BusymateChatMessage *message)
{
  return busymate_chat_message_parse (json, strlen (json), message);
}

static void
test_unread_message (void)
{
  BusymateChatMessage m;

  g_assert_true (parse ("{\"type\":\"support.chat.v1.unread\",\"n\":2,\"t\":\"Still thinking about the blue one?\",\"at\":\"2026-11-27T09:30:00.000Z\"}", &m));
  g_assert_cmpint (m.type, ==, BUSYMATE_CHAT_MESSAGE_UNREAD);
  g_assert_cmpint (m.unread->count, ==, 2);
  g_assert_cmpstr (m.unread->preview, ==, "Still thinking about the blue one?");
  g_assert_cmpint (m.unread->at, ==, 1795771800);
  {
    g_autofree char *badge = busymate_unread_get_badge_text (m.unread);
    g_assert_cmpstr (badge, ==, "2");
  }
  busymate_chat_message_clear (&m);

  /* a bare count, nulls, an integer-valued float */
  g_assert_true (parse ("{\"type\":\"support.chat.v1.unread\",\"n\":0}", &m));
  g_assert_cmpint (m.unread->count, ==, 0);
  busymate_chat_message_clear (&m);
  g_assert_true (parse ("{\"type\":\"support.chat.v1.unread\",\"n\":3.0,\"t\":null,\"at\":null}", &m));
  g_assert_cmpint (m.unread->count, ==, 3);
  g_assert_cmpstr (m.unread->preview, ==, "");
  busymate_chat_message_clear (&m);
}

static void
test_unread_preview (void)
{
  BusymateChatMessage m;
  g_autofree char *json = g_strdup_printf ("{\"type\":\"support.chat.v1.unread\",\"n\":1,\"t\":\"%.*s\"}", 200,
                                           "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa");

  g_assert_true (parse (json, &m));
  g_assert_cmpuint (g_utf8_strlen (m.unread->preview, -1), ==, 80);
  busymate_chat_message_clear (&m);
  g_assert_true (parse ("{\"type\":\"support.chat.v1.unread\",\"n\":1,\"t\":\"  one\\ntwo\\u0007three  \"}", &m));
  g_assert_cmpstr (m.unread->preview, ==, "one two three");
  busymate_chat_message_clear (&m);
  /* characters, not bytes */
  g_assert_true (parse ("{\"type\":\"support.chat.v1.unread\",\"n\":1,\"t\":\"\\u00e9\\u00e9\\u00e9\"}", &m));
  g_assert_cmpstr (m.unread->preview, ==, "\xc3\xa9\xc3\xa9\xc3\xa9");
  busymate_chat_message_clear (&m);
}

static void
test_malformed_unread (void)
{
  const char *bad[] = {
    "{\"type\":\"support.chat.v1.unread\"}",
    "{\"type\":\"support.chat.v1.unread\",\"n\":\"2\"}",
    "{\"type\":\"support.chat.v1.unread\",\"n\":true}",
    "{\"type\":\"support.chat.v1.unread\",\"n\":-1}",
    "{\"type\":\"support.chat.v1.unread\",\"n\":1.5}",
    "{\"type\":\"support.chat.v1.unread\",\"n\":10000}",
    "{\"type\":\"support.chat.v1.unread\",\"n\":1,\"t\":7}",
    "{\"type\":\"support.chat.v1.unread\",\"n\":1,\"t\":[\"x\"]}",
    "{\"type\":\"support.chat.v1.unread\",\"n\":1,\"at\":1795000000}",
    "{\"type\":\"support.chat.v1.unread\",\"n\":1,\"at\":\"yesterday\"}",
    NULL,
  };

  for (gsize i = 0; bad[i] != NULL; i++)
    {
      BusymateChatMessage m;

      g_assert_false (parse (bad[i], &m));
      busymate_chat_message_clear (&m);
    }
  {
    BusymateChatMessage m;

    g_assert_true (parse ("{\"type\":\"support.chat.v1.unread\",\"n\":9999}", &m));
    busymate_chat_message_clear (&m);
  }
}

static void
test_identity_and_unknown (void)
{
  BusymateChatMessage m;
  g_autofree char *good = g_strdup_printf ("{\"type\":\"support.chat.v1.identity\",\"v\":\"%s\"}", TOKEN);
  g_autofree char *long_token = g_strdup_printf ("{\"type\":\"support.chat.v1.identity\",\"v\":\"%.*s\"}", 2049,
                                                 "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa");
  const char *bad_tokens[] = { "", "short", "has space in the token value", "quote\\\"in-the-token-value", "<script>alert(1)</script>", NULL };

  g_assert_true (parse (good, &m));
  g_assert_cmpint (m.type, ==, BUSYMATE_CHAT_MESSAGE_IDENTITY);
  g_assert_cmpstr (m.token, ==, TOKEN);
  busymate_chat_message_clear (&m);
  for (gsize i = 0; bad_tokens[i] != NULL; i++)
    {
      g_autofree char *json = g_strdup_printf ("{\"type\":\"support.chat.v1.identity\",\"v\":\"%s\"}", bad_tokens[i]);

      g_assert_false (parse (json, &m));
      busymate_chat_message_clear (&m);
    }
  g_assert_false (parse (long_token, &m));
  g_assert_false (parse ("{\"type\":\"support.chat.v1.identity\",\"v\":42}", &m));
  g_assert_false (parse ("{\"type\":\"support.chat.v1.identity\"}", &m));
  /* the host -> frame sign-in offer of the same name carries no `v`: not ours */
  g_assert_false (parse ("{\"type\":\"support.chat.v1.identity\",\"token\":\"abc\",\"nonce\":\"n\"}", &m));

  g_assert_false (parse ("{\"type\":\"support.chat.v1.open\"}", &m));     /* open goes app -> page only */
  g_assert_false (parse ("{\"type\":\"support.chat.v2.unread\",\"n\":1}", &m));
  g_assert_false (parse ("{\"type\":\"busymate.microphone.v1.request\",\"id\":\"1\"}", &m));
  g_assert_false (parse ("{\"n\":1}", &m));
  g_assert_false (parse ("{\"type\":5,\"n\":1}", &m));
  g_assert_false (parse ("42", &m));
  g_assert_false (parse ("[\"support.chat.v1.unread\"]", &m));
  g_assert_false (parse ("not json", &m));
  g_assert_false (parse ("", &m));
  g_assert_false (busymate_chat_message_parse (NULL, 0, &m));
  {
    g_autofree char *huge = g_strdup_printf ("{\"type\":\"support.chat.v1.unread\",\"n\":1,\"t\":\"%*s\"}", 17000, "");

    g_assert_false (parse (huge, &m));
  }
  g_assert_false (parse ("{\"type\":\"support.chat.v1.unread\",\"n\":1,\"a\":1,\"b\":1,\"c\":1,\"d\":1,\"e\":1,\"f\":1,\"g\":1,\"h\":1}", &m));
  g_assert_cmpstr (BUSYMATE_FU_OPEN_SCRIPT, ==, "window.postMessage({type:\"support.chat.v1.open\"},location.origin);");
}

static void
test_allowed_origins (void)
{
  const char *extra[] = { "https://Support.Acme.com/", "https://help.acme.com:8443", "http://plain.acme.com", "https://*.acme.com",
                          "https://acme.com/path", NULL };
  g_auto(GStrv) list = busymate_fu_allowed_origins ("acme", "https://busymate.ai/chat/w/acme?channel=desktop_sdk", extra);

  g_assert_cmpuint (g_strv_length (list), ==, 4);
  g_assert_cmpstr (list[0], ==, "https://busymate.ai");
  g_assert_cmpstr (list[1], ==, "https://acme.busymate.ai");
  g_assert_cmpstr (list[2], ==, "https://support.acme.com");
  g_assert_cmpstr (list[3], ==, "https://help.acme.com:8443");
  {
    g_auto(GStrv) plain = busymate_fu_allowed_origins ("Bad Slug", NULL, NULL);

    g_assert_cmpuint (g_strv_length (plain), ==, 1);
    g_assert_true (busymate_origin_in_list ("https://busymate.ai", (const char * const *) plain));
  }
}

static void
test_validators (void)
{
  g_assert_true (busymate_fu_is_valid_token (TOKEN));
  g_assert_false (busymate_fu_is_valid_token ("tooshort"));
  g_assert_true (busymate_fu_is_valid_assistant ("acme"));
  g_assert_true (busymate_fu_is_valid_assistant ("a-b-1"));
  g_assert_false (busymate_fu_is_valid_assistant ("-acme"));
  g_assert_false (busymate_fu_is_valid_assistant ("Acme"));
  g_assert_false (busymate_fu_is_valid_assistant (""));
  g_assert_true (busymate_fu_is_valid_host_app_id ("com.acme.desktop"));
  g_assert_false (busymate_fu_is_valid_host_app_id ("1bad"));
}

static void
test_unread_request (void)
{
  g_autofree char *uri = busymate_fu_unread_uri ("https://busymate.ai");
  g_autofree char *body = busymate_fu_unread_body ("acme", TOKEN);
  BusymateUnread *value = NULL;

  g_assert_cmpstr (uri, ==, "https://busymate.ai/api/chat/unread");
  g_assert_nonnull (strstr (body, "\"a\":\"acme\""));
  g_assert_nonnull (strstr (body, TOKEN));
  g_assert_null (busymate_fu_unread_body ("acme", "short"));
  g_assert_null (busymate_fu_unread_body ("Bad Slug", TOKEN));
  {
    g_autofree char *http = busymate_fu_unread_uri ("http://busymate.ai");

    g_assert_null (http);
  }

  g_assert_true (busymate_fu_unread_answer (204, NULL, 0, &value));
  g_assert_cmpint (value->count, ==, 0);
  busymate_unread_free (value);
  g_assert_true (busymate_fu_unread_answer (200, "{\"n\":2,\"t\":\"Hi\",\"at\":\"2026-11-27T09:30:00Z\"}", strlen ("{\"n\":2,\"t\":\"Hi\",\"at\":\"2026-11-27T09:30:00Z\"}"), &value));
  g_assert_cmpint (value->count, ==, 2);
  g_assert_cmpstr (value->preview, ==, "Hi");
  busymate_unread_free (value);
  g_assert_false (busymate_fu_unread_answer (500, "{\"n\":2}", strlen ("{\"n\":2}"), &value));
  g_assert_false (busymate_fu_unread_answer (200, "{\"n\":\"x\"}", strlen ("{\"n\":\"x\"}"), &value));
  g_assert_false (busymate_fu_unread_answer (301, NULL, 0, &value));
}

static void
test_unread_state (void)
{
  BusymateUnreadState state;
  g_autoptr(BusymateUnread) one = busymate_unread_new (1, "Hello", 1000);
  g_autoptr(BusymateUnread) newer = busymate_unread_new (2, "Newer", 2000);
  g_autoptr(BusymateUnread) bare = busymate_unread_new (2, "", 0);
  g_autoptr(BusymateUnread) none = busymate_unread_new (0, "", 0);
  g_autoptr(BusymateUnread) teaser = NULL;

  busymate_unread_state_init (&state, NULL);
  g_assert_true (busymate_unread_state_apply (&state, one));
  g_assert_false (busymate_unread_state_apply (&state, one));
  teaser = busymate_unread_state_teaser (&state);
  g_assert_nonnull (teaser);
  g_clear_pointer (&teaser, busymate_unread_free);

  /* closing the bubble leaves the count */
  busymate_unread_state_dismiss (&state);
  g_assert_null (teaser = busymate_unread_state_teaser (&state));
  g_assert_cmpint (state.unread->count, ==, 1);
  /* a newer message teases again */
  g_assert_true (busymate_unread_state_apply (&state, newer));
  teaser = busymate_unread_state_teaser (&state);
  g_assert_nonnull (teaser);
  g_clear_pointer (&teaser, busymate_unread_free);
  /* a bare count for the same count keeps the preview we have */
  g_assert_false (busymate_unread_state_apply (&state, bare));
  g_assert_cmpstr (state.unread->preview, ==, "Newer");
  /* seen: clears, and forgets the dismissal */
  busymate_unread_state_dismiss (&state);
  g_assert_true (busymate_unread_state_apply (&state, none));
  g_assert_null (state.dismissed_key);
  busymate_unread_state_dismiss (&state);   /* nothing unread: nothing to dismiss */
  g_assert_null (state.dismissed_key);
  busymate_unread_state_clear (&state);
  {
    g_autofree char *badge = NULL;
    g_autoptr(BusymateUnread) many = busymate_unread_new (120, "", 0);

    badge = busymate_unread_get_badge_text (many);
    g_assert_cmpstr (badge, ==, "99+");
  }
}

static const char OPENER_JSON[] =
  "{\"id\":\"op_1\",\"render\":\"r9\",\"variant_id\":\"v-a\",\"messages\":[\"Hi there\",\"Need a hand?\"],"
  "\"replies\":[\"Pricing\",\"Talk to a human\"],\"trigger\":{\"kind\":\"delay\",\"value\":3}}";

static BusymateOpener *
opener_from (const char *json)
{
  return busymate_opener_parse (json, strlen (json), "screen:Plans");
}

static void
test_opener_parse (void)
{
  g_autoptr(BusymateOpener) o = opener_from (OPENER_JSON);

  g_assert_nonnull (o);
  g_assert_cmpstr (o->id, ==, "op_1");
  g_assert_cmpstr (o->render, ==, "r9");
  g_assert_cmpstr (o->variant_id, ==, "v-a");
  g_assert_cmpuint (g_strv_length (o->messages), ==, 2);
  g_assert_cmpuint (g_strv_length (o->quick_replies), ==, 2);
  g_assert_cmpint (o->trigger_kind, ==, BUSYMATE_TRIGGER_DELAY);
  g_assert_cmpint (o->trigger_value, ==, 3);
  g_assert_true (o->followups_win);
  g_assert_null (o->limits);
  g_assert_cmpstr (o->screen, ==, "screen:Plans");
}

static void
test_opener_optional_and_clamped (void)
{
  g_autoptr(BusymateOpener) minimal = opener_from ("{\"id\":\"a\",\"render\":\"b\",\"messages\":[\"Hello\"]}");
  g_autoptr(BusymateOpener) scroll = opener_from ("{\"id\":\"a\",\"render\":\"b\",\"messages\":[\"Hello\"],\"trigger\":{\"kind\":\"scroll\",\"value\":999}}");
  g_autoptr(BusymateOpener) caps = opener_from ("{\"id\":\"a\",\"render\":\"b\",\"messages\":[\"Hello\"],\"test\":true,"
                                               "\"caps\":{\"per_visit\":2,\"per_week\":5,\"quiet_days\":1,\"followups_win\":false,\"sound\":true,\"small_screen_badge_only\":true}}");

  g_assert_nonnull (minimal);
  g_assert_null (minimal->variant_id);
  g_assert_cmpuint (g_strv_length (minimal->quick_replies), ==, 0);
  g_assert_cmpint (minimal->trigger_value, ==, 0);
  g_assert_nonnull (scroll);
  g_assert_cmpint (scroll->trigger_kind, ==, BUSYMATE_TRIGGER_SCROLL);
  g_assert_cmpint (scroll->trigger_value, ==, 60);
  g_assert_nonnull (caps);
  g_assert_true (caps->is_test);
  g_assert_false (caps->followups_win);
  g_assert_true (caps->sound);
  g_assert_cmpint (caps->limits->per_visit, ==, 2);
  g_assert_cmpint (caps->limits->per_week, ==, 5);
  g_assert_cmpint (caps->limits->quiet_days_after_dismiss, ==, 1);
}

static void
test_small_window_badge_only (void)
{
  g_autoptr(BusymateOpener) badge_only = opener_from ("{\"id\":\"a\",\"render\":\"b\",\"messages\":[\"Hello\"],\"caps\":{\"small_screen_badge_only\":true}}");
  g_autoptr(BusymateOpener) plain = opener_from ("{\"id\":\"a\",\"render\":\"b\",\"messages\":[\"Hello\"]}");

  g_assert_true (busymate_opener_shows_bubbles (badge_only, -1));      /* not measured yet: show */
  g_assert_false (busymate_opener_shows_bubbles (badge_only, 479));
  g_assert_true (busymate_opener_shows_bubbles (badge_only, 480));
  g_assert_true (busymate_opener_shows_bubbles (badge_only, 1200));    /* resized wider: the bubbles return */
  g_assert_true (busymate_opener_shows_bubbles (plain, 300));          /* the flag is off */
  g_assert_false (busymate_opener_shows_bubbles (NULL, 1200));
}

static void
test_opener_malformed (void)
{
  const char *bad[] = {
    "{}",
    "{\"id\":\"a\",\"render\":\"b\"}",
    "{\"id\":\"a\",\"render\":\"b\",\"messages\":[]}",
    "{\"id\":\"a\",\"render\":\"b\",\"messages\":[\"  \",3]}",
    "{\"id\":\"a b\",\"render\":\"b\",\"messages\":[\"Hello\"]}",
    "{\"id\":\"a\",\"render\":\"\",\"messages\":[\"Hello\"]}",
    "{\"id\":\"a\",\"render\":\"b\",\"variant_id\":\"x y\",\"messages\":[\"Hello\"]}",
    "{\"id\":\"a\",\"render\":\"b\",\"messages\":[\"Hello\"],\"trigger\":{\"kind\":\"teleport\"}}",
    "{\"id\":\"a\",\"render\":\"b\",\"messages\":\"Hello\"}",
    "[]",
    "nope",
    NULL,
  };

  for (gsize i = 0; bad[i] != NULL; i++)
    g_assert_null (opener_from (bad[i]));
}

static void
test_opener_bounds (void)
{
  g_autoptr(BusymateOpener) o = opener_from ("{\"id\":\"a\",\"render\":\"b\",\"messages\":[\"one\",\"two\",\"three\",\"four\"],"
                                            "\"replies\":[\"a\",\"b\",\"c\",\"d\",\"e\"]}");

  g_assert_nonnull (o);
  g_assert_cmpuint (g_strv_length (o->messages), ==, 3);
  g_assert_cmpuint (g_strv_length (o->quick_replies), ==, 4);
  {
    g_autofree char *long_text = g_strnfill (400, 'x');
    g_autofree char *json = g_strdup_printf ("{\"id\":\"a\",\"render\":\"b\",\"messages\":[\"%s\"],\"replies\":[\"%s\"]}", long_text, long_text);
    g_autoptr(BusymateOpener) cut = opener_from (json);

    g_assert_cmpuint (strlen (cut->messages[0]), ==, 300);
    g_assert_cmpuint (strlen (cut->quick_replies[0]), ==, 60);
  }
  {
    g_autoptr(BusymateOpener) clean = opener_from ("{\"id\":\"a\",\"render\":\"b\",\"messages\":[\"  Hi\\u0007 there\\n\"]}");

    g_assert_cmpstr (clean->messages[0], ==, "Hi  there");
  }
}

static void
test_screen_keys_and_locales (void)
{
  g_autofree char *a = busymate_fu_screen_normalize ("  Plans  ");
  g_autofree char *b = busymate_fu_screen_normalize ("Plans/Pro: v2.1_x-y");
  g_autofree char *c = busymate_fu_screen_normalize ("bad<script>");
  g_autofree char *d = busymate_fu_screen_normalize ("");
  g_autofree char *long_key = g_strnfill (121, 'a');
  g_autofree char *e = busymate_fu_screen_normalize (long_key);
  g_autofree char *f = busymate_fu_page_key ("Plans");
  g_autofree char *g = busymate_fu_page_key ("/pricing");
  g_autofree char *h = busymate_fu_page_key ("screen:Plans");

  g_assert_cmpstr (a, ==, "Plans");
  g_assert_cmpstr (b, ==, "Plans/Pro: v2.1_x-y");
  g_assert_cmpstr (c, ==, "");
  g_assert_cmpstr (d, ==, "");
  g_assert_cmpstr (e, ==, "");
  g_assert_cmpstr (f, ==, "screen:Plans");
  g_assert_cmpstr (g, ==, "/pricing");
  g_assert_cmpstr (h, ==, "screen:Plans");
  {
    struct { const char *in, *out; } cases[] = {
      { "en", "en" }, { "ro-MD", "ro-MD" }, { "zh-Hant-TW", "zh-Hant-TW" }, { "e", "en" }, { "english", "en" },
      { "en_US", "en" }, { "", "en" }, { NULL, "en" }, { "en-US-x-y", "en" },
    };

    for (gsize i = 0; i < G_N_ELEMENTS (cases); i++)
      {
        g_autofree char *value = busymate_fu_locale_normalize (cases[i].in);

        g_assert_cmpstr (value, ==, cases[i].out);
      }
  }
}

static GHashTable *
query_of (const char *uri)
{
  GHashTable *table = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_free);
  const char *q = strchr (uri, '?');
  g_auto(GStrv) items = q != NULL ? g_strsplit (q + 1, "&", -1) : NULL;

  for (gsize i = 0; items != NULL && items[i] != NULL; i++)
    {
      char *eq = strchr (items[i], '=');
      char *key = eq != NULL ? g_strndup (items[i], (gsize) (eq - items[i])) : g_strdup (items[i]);
      char *value = eq != NULL ? g_uri_unescape_string (eq + 1, NULL) : g_strdup ("");

      g_hash_table_replace (table, key, value);
    }
  return table;
}

static void
test_get_request (void)
{
  g_autofree char *uri = busymate_fu_opener_get_uri ("https://busymate.ai", "acme", "Plans", "ro-MD", TRUE, TOKEN, FALSE, 1);
  g_autoptr(GHashTable) q = NULL;

  g_assert_nonnull (uri);
  g_assert_true (g_str_has_prefix (uri, "https://busymate.ai/api/openers/v1?"));
  q = query_of (uri);
  g_assert_cmpstr (g_hash_table_lookup (q, "a"), ==, "acme");
  g_assert_cmpstr (g_hash_table_lookup (q, "p"), ==, "screen:Plans");
  g_assert_cmpstr (g_hash_table_lookup (q, "l"), ==, "ro-MD");
  g_assert_cmpstr (g_hash_table_lookup (q, "r"), ==, "1");
  g_assert_cmpstr (g_hash_table_lookup (q, "s"), ==, "linux");
  g_assert_cmpstr (g_hash_table_lookup (q, "v"), ==, TOKEN);
  g_assert_cmpstr (g_hash_table_lookup (q, "n"), ==, "1");
  g_assert_null (g_hash_table_lookup (q, "x"));
  {
    g_autofree char *plain = busymate_fu_opener_get_uri ("https://busymate.ai", "acme", "/pricing", NULL, FALSE, NULL, TRUE, 0);
    g_autoptr(GHashTable) p = query_of (plain);

    g_assert_cmpstr (g_hash_table_lookup (p, "p"), ==, "/pricing");
    g_assert_cmpstr (g_hash_table_lookup (p, "l"), ==, "en");
    g_assert_cmpstr (g_hash_table_lookup (p, "r"), ==, "0");
    g_assert_cmpstr (g_hash_table_lookup (p, "x"), ==, "1");
    g_assert_cmpstr (g_hash_table_lookup (p, "n"), ==, "1");
    g_assert_null (g_hash_table_lookup (p, "v"));
  }
  g_assert_null (busymate_fu_opener_get_uri ("https://busymate.ai", "acme", "bad<>", "en", FALSE, NULL, FALSE, 1));
  g_assert_null (busymate_fu_opener_get_uri ("http://busymate.ai", "acme", "Plans", "en", FALSE, NULL, FALSE, 1));
  g_assert_null (busymate_fu_opener_get_uri ("https://busymate.ai", "Bad Slug", "Plans", "en", FALSE, NULL, FALSE, 1));
}

static void
test_event_requests (void)
{
  g_autoptr(BusymateOpener) o = opener_from (OPENER_JSON);
  g_autofree char *shown = busymate_fu_opener_event_body (BUSYMATE_OPENER_EVENT_SHOWN, o, "acme", TOKEN, -1);
  g_autofree char *replied = busymate_fu_opener_event_body (BUSYMATE_OPENER_EVENT_REPLIED, o, "acme", NULL, 1);
  g_autofree char *held = busymate_fu_opener_event_body (BUSYMATE_OPENER_EVENT_HELD, o, "acme", NULL, -1);
  g_autofree char *uri = busymate_fu_opener_event_uri ("https://busymate.ai");

  g_assert_cmpstr (uri, ==, "https://busymate.ai/api/openers/v1/event");
  g_assert_nonnull (strstr (shown, "\"e\":\"shown\""));
  g_assert_nonnull (strstr (shown, "\"variant_id\":\"v-a\""));
  g_assert_nonnull (strstr (shown, "\"s\":\"linux\""));
  g_assert_nonnull (strstr (shown, "\"p\":\"screen:Plans\""));
  g_assert_nonnull (strstr (shown, "\"render\":\"r9\""));
  g_assert_nonnull (strstr (shown, TOKEN));
  /* a tapped reply is reported as tapped with its index; the server alone records `replied` */
  g_assert_nonnull (strstr (replied, "\"e\":\"tapped\""));
  g_assert_nonnull (strstr (replied, "\"i\":1"));
  g_assert_null (strstr (replied, "\"v\":"));
  /* held (control group) has no render */
  g_assert_nonnull (strstr (held, "\"e\":\"held\""));
  g_assert_null (strstr (held, "\"render\""));
}

static void
test_seeded_uri (void)
{
  g_autoptr(BusymateOpener) o = opener_from (OPENER_JSON);
  g_autofree char *plain = busymate_fu_seed_uri ("https://busymate.ai/chat/w/acme?channel=desktop_sdk&sdkVersion=1.1.0", o, -1);
  g_autofree char *reply = busymate_fu_seed_uri ("https://busymate.ai/chat/w/acme?channel=desktop_sdk&sdkVersion=1.1.0", o, 1);
  g_autofree char *bad_index = busymate_fu_seed_uri ("https://busymate.ai/chat/w/acme?x=1", o, 9);
  g_autofree char *replaced = busymate_fu_seed_uri ("https://busymate.ai/chat/w/acme?opener=old.x&reply=0&x=1#top", o, -1);

  g_assert_cmpstr (plain, ==, "https://busymate.ai/chat/w/acme?channel=desktop_sdk&sdkVersion=1.1.0&opener=op_1.r9"
                              "&opener_variant=v-a&opener_page=screen%3APlans&opener_surface=linux");
  g_assert_nonnull (strstr (reply, "&opener=op_1.r9&reply=1&"));
  g_assert_null (strstr (bad_index, "reply="));
  g_assert_cmpstr (replaced, ==, "https://busymate.ai/chat/w/acme?x=1&opener=op_1.r9&opener_variant=v-a&opener_page=screen%3APlans&opener_surface=linux#top");
  {
    g_autofree char *launch = busymate_fu_launch_uri ("https://busymate.ai/chat/w/acme?channel=desktop_sdk&sdkVersion=0.1", "1.1.0+b", "com.acme.app");

    g_assert_cmpstr (launch, ==, "https://busymate.ai/chat/w/acme?channel=desktop_sdk&sdkVersion=1.1.0%2Bb&hostAppId=com.acme.app");
  }
  {
    g_autofree char *no_query = busymate_fu_launch_uri ("https://busymate.ai/chat/w/acme", "1.1.0", "1bad");

    g_assert_cmpstr (no_query, ==, "https://busymate.ai/chat/w/acme?sdkVersion=1.1.0");
  }
  {
    g_autoptr(BusymateOpener) control = busymate_fu_holdout ("6f0d2f0a-3c1b-4c9e-8f0a-1a2b3c4d5e6f.0a1b2c3d-4e5f-4a6b-8c7d-9e0f1a2b3c4d", "screen:Plans", TRUE);
    g_autofree char *held = NULL;

    g_assert_nonnull (control);
    g_assert_cmpstr (control->render, ==, "");
    held = busymate_fu_held_uri ("https://busymate.ai/chat/w/acme?x=1", control);
    g_assert_nonnull (strstr (held, "opener_held=6f0d2f0a-3c1b-4c9e-8f0a-1a2b3c4d5e6f.0a1b2c3d-4e5f-4a6b-8c7d-9e0f1a2b3c4d"));
    g_assert_nonnull (strstr (held, "opener_test=1"));
    g_assert_nonnull (strstr (held, "&opener_surface=linux"));
    g_assert_null (busymate_fu_holdout ("not-a-uuid.also-not", "screen:Plans", FALSE));
    g_assert_null (busymate_fu_holdout (NULL, "screen:Plans", FALSE));
  }
}

static void
test_cacheable (void)
{
  g_assert_true (busymate_fu_opener_cacheable ("{\"id\":\"a\"}", strlen ("{\"id\":\"a\"}"), "public, max-age=60"));
  g_assert_false (busymate_fu_opener_cacheable ("{\"id\":\"a\"}", strlen ("{\"id\":\"a\"}"), "private, max-age=60"));
  g_assert_false (busymate_fu_opener_cacheable ("{\"id\":\"a\"}", strlen ("{\"id\":\"a\"}"), "No-Store"));
  g_assert_false (busymate_fu_opener_cacheable ("{\"id\":\"a\",\"private\":true}", strlen ("{\"id\":\"a\",\"private\":true}"), NULL));
  g_assert_true (busymate_fu_opener_cacheable ("{\"id\":\"a\",\"private\":false}", strlen ("{\"id\":\"a\",\"private\":false}"), NULL));
}

static const BusymateOpenerLimits DEFAULTS = { 1, 3, 7 };

static void
test_caps (void)
{
  BusymateOpenerCaps caps;
  gdouble day = 86400.0, now = 1000 * 86400.0;

  busymate_opener_caps_init (&caps);
  g_assert_false (busymate_opener_caps_has_history (&caps));
  g_assert_true (busymate_opener_caps_allows (&caps, now, &DEFAULTS));
  busymate_opener_caps_record_shown (&caps, now);
  g_assert_false (busymate_opener_caps_allows (&caps, now + 10, &DEFAULTS));                 /* one per launch */
  caps.visit_count = 0;                                                                      /* a new launch */
  busymate_opener_caps_record_shown (&caps, now + 1 * day);
  caps.visit_count = 0;
  busymate_opener_caps_record_shown (&caps, now + 2 * day);
  caps.visit_count = 0;
  g_assert_false (busymate_opener_caps_allows (&caps, now + 3 * day, &DEFAULTS));           /* three per 7 days */
  g_assert_true (busymate_opener_caps_allows (&caps, now + 8 * day, &DEFAULTS));            /* the oldest left the window */
  busymate_opener_caps_reset (&caps);
  busymate_opener_caps_record_dismissed (&caps, now);
  g_assert_false (busymate_opener_caps_allows (&caps, now + 6 * day, &DEFAULTS));           /* seven quiet days */
  g_assert_true (busymate_opener_caps_allows (&caps, now + 8 * day, &DEFAULTS));
  {
    BusymateOpenerLimits console = { 5, 10, 0 };

    g_assert_true (busymate_opener_caps_allows (&caps, now + 1, &console));
  }
  busymate_opener_caps_clear (&caps);
  {
    g_autoptr(BusymateOpenerLimits) never = busymate_opener_limits_new (-1, -2, -3);

    g_assert_cmpint (never->per_visit, ==, 0);
    g_assert_cmpint (never->per_week, ==, 0);
    g_assert_cmpint (never->quiet_days_after_dismiss, ==, 0);
  }
}

static void
test_state_file (void)
{
  g_autofree char *dir = g_dir_make_tmp ("busymate-state-XXXXXX", NULL);
  g_autofree char *path = busymate_fu_state_path (dir, "acme");
  BusymateFollowupsState state, loaded;

  g_assert_null (busymate_fu_state_path (dir, "Bad Slug"));
  busymate_fu_state_init (&state);
  busymate_fu_state_init (&loaded);
  busymate_opener_caps_record_shown (&state.caps, 1000.0);
  busymate_opener_caps_record_dismissed (&state.caps, 2000.0);
  state.dismissed_key = g_strdup ("1795771800|Hello");
  g_hash_table_replace (state.visits, g_strdup ("screen:Plans"), GINT_TO_POINTER (3));
  g_assert_true (busymate_fu_state_save (&state, path));
  busymate_fu_state_load (&loaded, path);
  g_assert_cmpuint (loaded.caps.shown->len, ==, 1);
  g_assert_cmpfloat (g_array_index (loaded.caps.shown, gdouble, 0), ==, 1000.0);
  g_assert_cmpfloat (loaded.caps.dismissed_at, ==, 2000.0);
  g_assert_cmpstr (loaded.dismissed_key, ==, "1795771800|Hello");
  g_assert_cmpint (GPOINTER_TO_INT (g_hash_table_lookup (loaded.visits, "screen:Plans")), ==, 3);
  /* the file is private to the user */
  {
    GStatBuf st;

    g_assert_cmpint (g_stat (path, &st), ==, 0);
    g_assert_cmpuint (st.st_mode & 0077, ==, 0);
  }
  /* bad files load as empty */
  g_assert_true (g_file_set_contents (path, "{\"shown\":[\"x\",1,2],\"dismissed\":\"no\",\"visits\":{\"a\":-1}}", -1, NULL));
  busymate_fu_state_load (&loaded, path);
  g_assert_cmpuint (loaded.caps.shown->len, ==, 2);
  g_assert_cmpfloat (loaded.caps.dismissed_at, ==, 0.0);
  g_assert_cmpuint (g_hash_table_size (loaded.visits), ==, 0);
  g_assert_true (g_file_set_contents (path, "garbage", -1, NULL));
  busymate_fu_state_load (&loaded, path);
  g_assert_cmpuint (loaded.caps.shown->len, ==, 0);
  busymate_fu_state_clear (&state);
  busymate_fu_state_clear (&loaded);
  g_remove (path);
  g_rmdir (dir);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/followups/unread/message", test_unread_message);
  g_test_add_func ("/followups/unread/preview", test_unread_preview);
  g_test_add_func ("/followups/unread/malformed", test_malformed_unread);
  g_test_add_func ("/followups/identity-and-unknown", test_identity_and_unknown);
  g_test_add_func ("/followups/origins", test_allowed_origins);
  g_test_add_func ("/followups/validators", test_validators);
  g_test_add_func ("/followups/unread/request", test_unread_request);
  g_test_add_func ("/followups/unread/state", test_unread_state);
  g_test_add_func ("/openers/parse", test_opener_parse);
  g_test_add_func ("/openers/optional", test_opener_optional_and_clamped);
  g_test_add_func ("/openers/small-window", test_small_window_badge_only);
  g_test_add_func ("/openers/malformed", test_opener_malformed);
  g_test_add_func ("/openers/bounds", test_opener_bounds);
  g_test_add_func ("/openers/keys", test_screen_keys_and_locales);
  g_test_add_func ("/openers/get", test_get_request);
  g_test_add_func ("/openers/events", test_event_requests);
  g_test_add_func ("/openers/seed", test_seeded_uri);
  g_test_add_func ("/openers/cacheable", test_cacheable);
  g_test_add_func ("/openers/caps", test_caps);
  g_test_add_func ("/followups/state-file", test_state_file);
  return g_test_run ();
}
