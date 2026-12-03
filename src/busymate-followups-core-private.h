/* Busymate AI SDK for Linux — follow-ups and openers: the WebKit-free half, shared by the
 * library and its unit tests. Mirrors BusymateUnread.swift / BusymateOpener.swift of the iOS SDK.
 */
#pragma once

#define BUSYMATE_INSIDE
#include "busymate/busymate-followups-types.h"
#undef BUSYMATE_INSIDE

#include <json-glib/json-glib.h>

G_BEGIN_DECLS

#define BUSYMATE_FU_MAX_MESSAGE_BYTES (16 * 1024)
#define BUSYMATE_FU_MAX_UNREAD 9999
#define BUSYMATE_FU_MAX_PREVIEW 80
#define BUSYMATE_OPENER_MAX_BYTES 8192
#define BUSYMATE_OPENER_MAX_MESSAGES 3
#define BUSYMATE_OPENER_MAX_REPLIES 4
#define BUSYMATE_OPENER_MAX_MESSAGE_LEN 300
#define BUSYMATE_OPENER_MAX_REPLY_LEN 60
#define BUSYMATE_OPENER_MAX_SCREEN_LEN 120

/* The script the app runs in the chat page to ask it to show the conversation: a constant. */
#define BUSYMATE_FU_OPEN_SCRIPT "window.postMessage({type:\"support.chat.v1.open\"},location.origin);"

gboolean busymate_fu_is_valid_token     (const char *value);
gboolean busymate_fu_is_valid_assistant (const char *value);
gboolean busymate_fu_is_valid_host_app_id (const char *value);

typedef enum {
  BUSYMATE_CHAT_MESSAGE_UNREAD,
  BUSYMATE_CHAT_MESSAGE_IDENTITY,
} BusymateChatMessageType;

typedef struct {
  BusymateChatMessageType type;
  BusymateUnread         *unread;   /* UNREAD */
  char                   *token;    /* IDENTITY */
} BusymateChatMessage;

void     busymate_chat_message_clear (BusymateChatMessage *message);
/* Checks one message body (a JSON object as a string, at most 16 KB). FALSE = drop it. */
gboolean busymate_chat_message_parse (const char *json, gsize length, BusymateChatMessage *out);
/* The same for an already parsed object (the answer of POST /api/chat/unread gets type unread). */
gboolean busymate_chat_message_parse_object (JsonObject *object, BusymateChatMessage *out);

/* Origins that may talk to the app: busymate.ai, <assistant>.busymate.ai, the chat URL's, the host's exact ones. */
char   **busymate_fu_allowed_origins (const char *assistant, const char *chat_uri, const char * const *extra);

/* POST /api/chat/unread */
char           *busymate_fu_unread_uri   (const char *origin);
char           *busymate_fu_unread_body  (const char *assistant, const char *token);
/* 204 = nothing unread; 200 {"n","t","at"} = that; anything else FALSE (keep what we know). */
gboolean        busymate_fu_unread_answer (guint status, const char *body, gsize length, BusymateUnread **out);

/* What the launcher shows: the unread value, and whether its teaser bubble is up. */
typedef struct {
  BusymateUnread *unread;
  char           *dismissed_key;   /* "<time>|<preview>" of the message whose bubble was closed */
} BusymateUnreadState;

void            busymate_unread_state_init    (BusymateUnreadState *state, const char *dismissed_key);
void            busymate_unread_state_clear   (BusymateUnreadState *state);
gboolean        busymate_unread_state_apply   (BusymateUnreadState *state, const BusymateUnread *value);
void            busymate_unread_state_dismiss (BusymateUnreadState *state);
/* (transfer full) nullable */
BusymateUnread *busymate_unread_state_teaser  (const BusymateUnreadState *state);
char           *busymate_unread_key           (const BusymateUnread *unread);

/* Openers */
BusymateOpener *busymate_opener_parse  (const char *json, gsize length, const char *screen);
char           *busymate_fu_screen_normalize (const char *raw);   /* "" when not a valid key */
char           *busymate_fu_page_key         (const char *screen);
char           *busymate_fu_locale_normalize (const char *raw);
char           *busymate_fu_opener_get_uri   (const char *origin, const char *assistant, const char *screen,
                                              const char *locale, gboolean returning, const char *token,
                                              gboolean testing, gint visits);
typedef enum { BUSYMATE_OPENER_EVENT_SHOWN, BUSYMATE_OPENER_EVENT_TAPPED, BUSYMATE_OPENER_EVENT_REPLIED,
               BUSYMATE_OPENER_EVENT_DISMISSED, BUSYMATE_OPENER_EVENT_HELD } BusymateOpenerEvent;
char           *busymate_fu_opener_event_uri  (const char *origin);
char           *busymate_fu_opener_event_body (BusymateOpenerEvent event, const BusymateOpener *opener,
                                               const char *assistant, const char *token, gint reply_index);
BusymateOpener *busymate_fu_holdout           (const char *header, const char *screen, gboolean testing);
gboolean        busymate_fu_opener_cacheable  (const char *body, gsize length, const char *cache_control);
char           *busymate_fu_launch_uri        (const char *base, const char *sdk_version, const char *host_app_id);
char           *busymate_fu_seed_uri          (const char *base, const BusymateOpener *opener, gint reply);
char           *busymate_fu_held_uri          (const char *base, const BusymateOpener *control);

/* Caps: kept on the device, timestamps only. */
typedef struct {
  GArray  *shown;        /* gdouble unix seconds, newest last, at most 32 */
  gdouble  dismissed_at; /* 0 = never */
  gint     visit_count;  /* not stored: a new launch is a new visit */
} BusymateOpenerCaps;

void     busymate_opener_caps_init      (BusymateOpenerCaps *caps);
void     busymate_opener_caps_clear     (BusymateOpenerCaps *caps);
void     busymate_opener_caps_reset     (BusymateOpenerCaps *caps);
gboolean busymate_opener_caps_has_history (const BusymateOpenerCaps *caps);
gboolean busymate_opener_caps_allows    (const BusymateOpenerCaps *caps, gdouble now, const BusymateOpenerLimits *limits);
void     busymate_opener_caps_record_shown     (BusymateOpenerCaps *caps, gdouble now);
void     busymate_opener_caps_record_dismissed (BusymateOpenerCaps *caps, gdouble now);

/* The small state file (caps, the closed bubble, screen visit counts): JSON, mode 0600, one per assistant. */
typedef struct {
  BusymateOpenerCaps caps;
  char              *dismissed_key;
  GHashTable        *visits;     /* char* screen page key -> GINT_TO_POINTER (count) */
} BusymateFollowupsState;

void     busymate_fu_state_init  (BusymateFollowupsState *state);
void     busymate_fu_state_clear (BusymateFollowupsState *state);
char    *busymate_fu_state_path  (const char *directory, const char *assistant);
void     busymate_fu_state_load  (BusymateFollowupsState *state, const char *path);
gboolean busymate_fu_state_save  (const BusymateFollowupsState *state, const char *path);

G_END_DECLS
