/* Busymate AI SDK for Linux — follow-ups (unread badge + bubble) and openers (the assistant speaks first).
 */
#pragma once

#if !defined(BUSYMATE_INSIDE) && !defined(BUSYMATE_COMPILATION)
#error "Only <busymate/busymate.h> can be included directly."
#endif

#include <webkit/webkit.h>
#include <gtk/gtk.h>
#include <busymate/busymate-followups-types.h>

G_BEGIN_DECLS

#define BUSYMATE_TYPE_FOLLOWUPS (busymate_followups_get_type ())
G_DECLARE_FINAL_TYPE (BusymateFollowups, busymate_followups, BUSYMATE, FOLLOWUPS, GObject)

/**
 * BusymateTokenLoadFunc:
 * @assistant: the assistant slug
 * @user_data: the data you passed to busymate_followups_set_token_store()
 *
 * Returns: (transfer full) (nullable): the stored visitor token, or %NULL
 */
typedef char *(*BusymateTokenLoadFunc) (const char *assistant, gpointer user_data);

/**
 * BusymateTokenSaveFunc:
 * @assistant: the assistant slug
 * @token: (nullable): the visitor token to keep, or %NULL to delete it
 * @user_data: the data you passed to busymate_followups_set_token_store()
 */
typedef void (*BusymateTokenSaveFunc) (const char *assistant, const char *token, gpointer user_data);

BusymateFollowups *busymate_followups_new               (const char         *assistant,
                                                         const char         *chat_uri,
                                                         const char * const *origins);
const char        *busymate_followups_get_assistant     (BusymateFollowups  *self);

/* Set-up (before busymate_followups_start()). */
void               busymate_followups_set_openers       (BusymateFollowups  *self,
                                                         gboolean            enabled,
                                                         gboolean            testing);
void               busymate_followups_set_opener_limits (BusymateFollowups  *self,
                                                         gint                per_visit,
                                                         gint                per_week,
                                                         gint                quiet_days_after_dismiss);
void               busymate_followups_set_token_store   (BusymateFollowups  *self,
                                                         BusymateTokenLoadFunc load,
                                                         BusymateTokenSaveFunc save,
                                                         gpointer            user_data,
                                                         GDestroyNotify      destroy);
void               busymate_followups_set_state_directory (BusymateFollowups *self,
                                                         const char         *directory);
void               busymate_followups_start             (BusymateFollowups  *self);

/* The channel to the chat page. */
gboolean           busymate_followups_attach            (BusymateFollowups  *self,
                                                         WebKitWebView      *web_view);
void               busymate_followups_detach            (BusymateFollowups  *self);
void               busymate_followups_watch_window      (BusymateFollowups  *self,
                                                         GtkWindow          *window);

/* Actions. */
void               busymate_followups_refresh_unread    (BusymateFollowups  *self);
void               busymate_followups_open_chat         (BusymateFollowups  *self);
void               busymate_followups_chat_did_close    (BusymateFollowups  *self);
void               busymate_followups_dismiss_teaser    (BusymateFollowups  *self);
void               busymate_followups_reset             (BusymateFollowups  *self);
void               busymate_followups_set_screen        (BusymateFollowups  *self,
                                                         const char         *key);
void               busymate_followups_set_window_width  (BusymateFollowups  *self,
                                                         gdouble             width);
void               busymate_followups_tap_opener_reply  (BusymateFollowups  *self,
                                                         gint                index);
void               busymate_followups_dismiss_opener    (BusymateFollowups  *self);
char              *busymate_followups_chat_uri          (BusymateFollowups  *self,
                                                         const char         *base);
char              *busymate_followups_seeded_chat_uri   (BusymateFollowups  *self,
                                                         const char         *base);

/* Current values (also in the "unread-changed" / "opener-changed" signals). */
BusymateUnread    *busymate_followups_get_unread        (BusymateFollowups  *self);
BusymateUnread    *busymate_followups_get_teaser        (BusymateFollowups  *self);
BusymateOpener    *busymate_followups_get_opener        (BusymateFollowups  *self);
gint               busymate_followups_get_opener_badge  (BusymateFollowups  *self);
gint               busymate_followups_get_badge_count   (BusymateFollowups  *self);

G_END_DECLS
