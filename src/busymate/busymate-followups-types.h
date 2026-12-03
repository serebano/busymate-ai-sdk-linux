/* Busymate AI SDK for Linux — follow-ups and openers: the plain values (no WebKit, no GTK).
 */
#pragma once

#if !defined(BUSYMATE_INSIDE) && !defined(BUSYMATE_COMPILATION)
#error "Only <busymate/busymate.h> can be included directly."
#endif

#include <glib-object.h>

G_BEGIN_DECLS

/** BUSYMATE_FOLLOWUPS_HANDLER: the script message handler name (`window.webkit.messageHandlers.busymate`). */
#define BUSYMATE_FOLLOWUPS_HANDLER "busymate"
/** BUSYMATE_FOLLOWUPS_PLATFORM: the `s` value of the openers request. */
#define BUSYMATE_FOLLOWUPS_PLATFORM "linux"

/* ── BusymateUnread ─────────────────────────────────────────────────────── */

#define BUSYMATE_TYPE_UNREAD (busymate_unread_get_type ())

/**
 * BusymateUnread:
 * @count: unread messages from the assistant (follow-ups included); 0 = nothing unread
 * @preview: the first sentence of the newest unread message (at most 80 characters, links removed); may be empty
 * @at: when the newest unread message was sent, seconds since the Unix epoch; 0 when unknown
 */
typedef struct _BusymateUnread BusymateUnread;
struct _BusymateUnread {
  gint    count;
  char   *preview;
  gint64  at;
};

GType           busymate_unread_get_type       (void) G_GNUC_CONST;
BusymateUnread *busymate_unread_new            (gint count, const char *preview, gint64 at);
BusymateUnread *busymate_unread_copy           (const BusymateUnread *self);
void            busymate_unread_free           (BusymateUnread *self);
gboolean        busymate_unread_equal          (const BusymateUnread *a, const BusymateUnread *b);
char           *busymate_unread_get_badge_text (const BusymateUnread *self);

G_DEFINE_AUTOPTR_CLEANUP_FUNC (BusymateUnread, busymate_unread_free)

/* ── BusymateOpenerLimits ───────────────────────────────────────────────── */

#define BUSYMATE_TYPE_OPENER_LIMITS (busymate_opener_limits_get_type ())

/**
 * BusymateOpenerLimits:
 * @per_visit: openers per app launch
 * @per_week: openers in any rolling 7 days
 * @quiet_days_after_dismiss: days of quiet after the person closes one
 */
typedef struct _BusymateOpenerLimits BusymateOpenerLimits;
struct _BusymateOpenerLimits {
  gint per_visit;
  gint per_week;
  gint quiet_days_after_dismiss;
};

GType                 busymate_opener_limits_get_type (void) G_GNUC_CONST;
BusymateOpenerLimits *busymate_opener_limits_new      (gint per_visit, gint per_week, gint quiet_days_after_dismiss);
BusymateOpenerLimits *busymate_opener_limits_copy     (const BusymateOpenerLimits *self);
void                  busymate_opener_limits_free     (BusymateOpenerLimits *self);

G_DEFINE_AUTOPTR_CLEANUP_FUNC (BusymateOpenerLimits, busymate_opener_limits_free)

/* ── BusymateOpener ─────────────────────────────────────────────────────── */

#define BUSYMATE_TYPE_OPENER (busymate_opener_get_type ())

/** BusymateTriggerKind: when an opener shows. A desktop app shows `scroll` and `exit` at once. */
typedef enum {
  BUSYMATE_TRIGGER_DELAY,
  BUSYMATE_TRIGGER_SCROLL,
  BUSYMATE_TRIGGER_EXIT,
} BusymateTriggerKind;

/**
 * BusymateOpener:
 * @id: the opener's id
 * @render: the cached rendering of it for this screen and language
 * @variant_id: (nullable): the variant being tried
 * @messages: (array zero-terminated=1): one to three messages, oldest first
 * @quick_replies: (array zero-terminated=1): zero to four suggested replies
 * @trigger_kind: when it shows
 * @trigger_value: seconds for a `delay` trigger (0 to 60)
 * @screen: the screen key it was chosen for
 * @limits: (nullable): caps the Console sent; they win over the SDK's
 * @followups_win: a waiting follow-up holds the opener back
 * @small_screen_badge_only: the Console asks for the badge only on small screens: a window narrower than 480 px hides the bubbles
 * @is_test: a Testing-status opener (events are test traffic)
 * @sound: play a short system sound when it shows
 */
typedef struct _BusymateOpener BusymateOpener;
struct _BusymateOpener {
  char                 *id;
  char                 *render;
  char                 *variant_id;
  char                **messages;
  char                **quick_replies;
  BusymateTriggerKind   trigger_kind;
  gint                  trigger_value;
  char                 *screen;
  BusymateOpenerLimits *limits;
  gboolean              followups_win;
  gboolean              small_screen_badge_only;
  gboolean              is_test;
  gboolean              sound;
};

GType           busymate_opener_get_type (void) G_GNUC_CONST;
BusymateOpener *busymate_opener_copy     (const BusymateOpener *self);
void            busymate_opener_free     (BusymateOpener *self);
gboolean        busymate_opener_equal    (const BusymateOpener *a, const BusymateOpener *b);
gboolean        busymate_opener_shows_bubbles (const BusymateOpener *self, gdouble window_width);

G_DEFINE_AUTOPTR_CLEANUP_FUNC (BusymateOpener, busymate_opener_free)

G_END_DECLS
