/* Busymate AI SDK for Linux — the built-in GTK4 launcher (plain GTK4, no libadwaita).
 *
 * `busymate_launcher_button_new`  a round chat button with the unread count as a badge
 * `busymate_launcher_teaser_bubble_new`    the newest unread message as a small card: click opens the chat at it,
 *                                 the close control closes the card and leaves the message unread
 * `busymate_launcher_opener_bubbles_new`   the opener's messages as bubbles, then its quick replies, with a close control
 * `busymate_launcher_new`         all three stacked, trailing-aligned: put it in the corner of your main window
 *
 * They follow the GTK theme (light and dark, through the theme's named colours), the "gtk-enable-animations"
 * setting (no motion when it is off) and the accessibility tree (names, descriptions, a close action).
 * Each widget follows the BusymateFollowups object it was made for and stops when it is destroyed.
 */
#define BUSYMATE_COMPILATION
#include "busymate/busymate-launcher.h"
#include "busymate-followups-core-private.h"

#include <string.h>

#define BUBBLE_WIDTH_CHARS 40
#define STAGGER_MS 320

/* One elevation for everything that floats over the window (the follow-up bubble, the opener bubbles, the quick
 * replies): a hairline edge in the theme's text colour (light in a dark theme), a tight contact shadow and a soft
 * ambient one, so a bubble reads on a white, grey, photo or dark window. The website widget's values (13%). */
static const char css[] =
  ".busymate-launcher-button { min-width: 56px; min-height: 56px; padding: 0; border-radius: 9999px;"
  "  background: @theme_selected_bg_color; color: @theme_selected_fg_color;"
  "  box-shadow: 0 4px 12px alpha(black, 0.28); }\n"
  ".busymate-launcher-button image { -gtk-icon-size: 24px; }\n"
  ".busymate-badge { background: @error_color; color: white; border-radius: 9999px; min-width: 20px; min-height: 20px;"
  "  padding: 0 5px; font-size: 11px; font-weight: bold; border: 2px solid @theme_bg_color; margin: -2px; }\n"
  ".busymate-bubble { background: @theme_base_color; color: @theme_fg_color; border-radius: 16px;"
  "  border: 1px solid alpha(@theme_fg_color, 0.13); padding: 0;"
  "  box-shadow: 0 1px 2px alpha(black, 0.13), 0 6px 20px alpha(black, 0.13); }\n"
  ".busymate-bubble-body { padding: 10px 12px; border-radius: 16px; background: transparent; }\n"
  ".busymate-bubble-heading { font-size: 12px; font-weight: 600; opacity: 0.7; }\n"
  ".busymate-bubble-text { font-size: 13px; }\n"
  ".busymate-scroll-room { margin: -20px; }\n"
  ".busymate-close { min-width: 24px; min-height: 24px; padding: 0; margin: 6px; border-radius: 9999px; }\n"
  ".busymate-reply { border-radius: 9999px; padding: 4px 14px; min-height: 32px; background: @theme_base_color;"
  "  border: 1px solid alpha(@theme_selected_bg_color, 0.6); color: @theme_selected_bg_color; font-size: 13px; font-weight: 500;"
  "  box-shadow: 0 1px 2px alpha(black, 0.13), 0 6px 20px alpha(black, 0.13); }\n";

static void
ensure_css (void)
{
  static gsize installed = 0;
  GdkDisplay *display = gdk_display_get_default ();

  if (display == NULL || !g_once_init_enter (&installed))
    return;
  {
    GtkCssProvider *provider = gtk_css_provider_new ();

#if GTK_CHECK_VERSION (4, 12, 0)
    gtk_css_provider_load_from_string (provider, css);
#else
    gtk_css_provider_load_from_data (provider, css, -1);
#endif
    gtk_style_context_add_provider_for_display (display, GTK_STYLE_PROVIDER (provider),
                                                GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref (provider);
  }
  g_once_init_leave (&installed, 1);
}

static gboolean
animations_enabled (void)
{
  gboolean on = TRUE;
  GtkSettings *settings = gtk_settings_get_default ();

  if (settings != NULL)
    g_object_get (settings, "gtk-enable-animations", &on, NULL);
  return on;
}

static void
set_name (GtkWidget *widget, const char *label, const char *description)
{
  gtk_accessible_update_property (GTK_ACCESSIBLE (widget), GTK_ACCESSIBLE_PROPERTY_LABEL, label, -1);
  if (description != NULL)
    gtk_accessible_update_property (GTK_ACCESSIBLE (widget), GTK_ACCESSIBLE_PROPERTY_DESCRIPTION, description, -1);
}

static GtkWidget *
wrapped_label (const char *text, const char *css_class)
{
  GtkWidget *label = gtk_label_new (text);

  gtk_label_set_wrap (GTK_LABEL (label), TRUE);
  gtk_label_set_wrap_mode (GTK_LABEL (label), PANGO_WRAP_WORD_CHAR);
  gtk_label_set_max_width_chars (GTK_LABEL (label), BUBBLE_WIDTH_CHARS);
  gtk_label_set_xalign (GTK_LABEL (label), 0.0);
  gtk_widget_add_css_class (label, css_class);
  return label;
}

static GtkWidget *
close_button (BusymateFollowups *followups, GCallback handler)
{
  g_autofree char *dismiss = NULL;
  GtkWidget *button = gtk_button_new_from_icon_name ("window-close-symbolic");

  g_object_get (followups, "dismiss-label", &dismiss, NULL);
  gtk_widget_add_css_class (button, "flat");
  gtk_widget_add_css_class (button, "busymate-close");
  gtk_widget_set_valign (button, GTK_ALIGN_START);
  gtk_widget_set_tooltip_text (button, dismiss);
  set_name (button, dismiss, NULL);
  g_signal_connect_object (button, "clicked", handler, followups, G_CONNECT_SWAPPED);
  return button;
}

/* A GtkRevealer clips its child, which cuts the bubbles' soft shadow at the revealer's edge. Clip only while it
 * slides; once fully shown let the shadow spill out. */
static void
on_child_revealed (GObject *object, GParamSpec *pspec, gpointer data)
{
  GtkRevealer *revealer = GTK_REVEALER (object);

  gtk_widget_set_overflow (GTK_WIDGET (revealer),
                           gtk_revealer_get_child_revealed (revealer) && gtk_revealer_get_reveal_child (revealer)
                             ? GTK_OVERFLOW_VISIBLE : GTK_OVERFLOW_HIDDEN);
}

static GtkWidget *
revealer_new (GtkWidget *child)
{
  GtkWidget *revealer = gtk_revealer_new ();
  gboolean motion = animations_enabled ();

  gtk_revealer_set_transition_type (GTK_REVEALER (revealer),
                                    motion ? GTK_REVEALER_TRANSITION_TYPE_SLIDE_UP : GTK_REVEALER_TRANSITION_TYPE_NONE);
  gtk_revealer_set_transition_duration (GTK_REVEALER (revealer), motion ? 220 : 0);
  gtk_revealer_set_child (GTK_REVEALER (revealer), child);
  g_signal_connect (revealer, "notify::child-revealed", G_CALLBACK (on_child_revealed), NULL);
  return revealer;
}

/* ── launcher button ────────────────────────────────────────────────────── */

typedef struct {
  GtkWidget *badge;
  GtkWidget *button;
} ButtonParts;

static void
button_update (BusymateFollowups *followups, ButtonParts *parts)
{
  gint count = busymate_followups_get_badge_count (followups);
  g_autoptr(BusymateUnread) unread = busymate_unread_new (count, "", 0);
  g_autofree char *text = busymate_unread_get_badge_text (unread);
  g_autofree char *launcher = NULL;
  g_autofree char *description = NULL;

  g_object_get (followups, "launcher-label", &launcher, NULL);
  if (count > 0)
    description = count == 1 ? g_strdup ("1 unread message") : g_strdup_printf ("%d unread messages", count);
  gtk_widget_set_visible (parts->badge, text != NULL);
  if (text != NULL)
    gtk_label_set_text (GTK_LABEL (parts->badge), text);
  set_name (parts->button, launcher, description);
}

static void
on_button_changed (BusymateFollowups *followups, gpointer ignored, GtkWidget *widget)
{
  button_update (followups, g_object_get_data (G_OBJECT (widget), "busymate-parts"));
}

/**
 * busymate_launcher_button_new:
 * @followups: the follow-ups object to follow
 *
 * A round chat button with the unread count as a badge. A click calls busymate_followups_open_chat().
 *
 * Returns: (transfer none): the widget
 */
GtkWidget *
busymate_launcher_button_new (BusymateFollowups *followups)
{
  GtkWidget *overlay;
  ButtonParts *parts;

  g_return_val_if_fail (BUSYMATE_IS_FOLLOWUPS (followups), NULL);
  ensure_css ();
  overlay = gtk_overlay_new ();
  parts = g_new0 (ButtonParts, 1);
  parts->button = gtk_button_new_from_icon_name ("chat-message-new-symbolic");
  gtk_widget_add_css_class (parts->button, "busymate-launcher-button");
  gtk_widget_set_cursor_from_name (parts->button, "pointer");
  g_signal_connect_object (parts->button, "clicked", G_CALLBACK (busymate_followups_open_chat), followups, G_CONNECT_SWAPPED);
  gtk_overlay_set_child (GTK_OVERLAY (overlay), parts->button);
  parts->badge = gtk_label_new ("");
  gtk_widget_add_css_class (parts->badge, "busymate-badge");
  gtk_widget_set_halign (parts->badge, GTK_ALIGN_END);
  gtk_widget_set_valign (parts->badge, GTK_ALIGN_START);
  gtk_widget_set_can_target (parts->badge, FALSE);
  gtk_accessible_update_property (GTK_ACCESSIBLE (parts->badge), GTK_ACCESSIBLE_PROPERTY_LABEL, "", -1);
  gtk_overlay_add_overlay (GTK_OVERLAY (overlay), parts->badge);
  gtk_widget_set_halign (overlay, GTK_ALIGN_END);
  g_object_set_data_full (G_OBJECT (overlay), "busymate-parts", parts, g_free);
  g_signal_connect_object (followups, "unread-changed", G_CALLBACK (on_button_changed), overlay, 0);
  g_signal_connect_object (followups, "opener-changed", G_CALLBACK (on_button_changed), overlay, 0);
  button_update (followups, parts);
  return overlay;
}

/* ── follow-up bubble ───────────────────────────────────────────────────── */

typedef struct {
  GtkWidget *revealer;
  GtkWidget *heading;
  GtkWidget *text;
  GtkWidget *open;
  GtkWidget *close;
  char      *title;
} TeaserParts;

static void
teaser_update (BusymateFollowups *followups, TeaserParts *parts)
{
  g_autoptr(BusymateUnread) teaser = busymate_followups_get_teaser (followups);
  g_autofree char *default_title = NULL;
  g_autofree char *fallback = NULL;
  g_autofree char *spoken = NULL;
  const char *heading;
  const char *text;

  g_object_get (followups, "teaser-title", &default_title, "teaser-fallback", &fallback, NULL);
  heading = parts->title != NULL ? parts->title : default_title;
  if (teaser != NULL)
    {
      text = teaser->preview[0] != '\0' ? teaser->preview : fallback;
      gtk_label_set_text (GTK_LABEL (parts->heading), heading);
      gtk_label_set_text (GTK_LABEL (parts->text), text);
      spoken = g_strdup_printf ("%s: %s", heading, text);
      set_name (parts->open, spoken, NULL);
    }
  gtk_revealer_set_reveal_child (GTK_REVEALER (parts->revealer), teaser != NULL);
  gtk_widget_set_visible (parts->revealer, teaser != NULL || gtk_revealer_get_child_revealed (GTK_REVEALER (parts->revealer)));
}

static void
on_teaser_changed (BusymateFollowups *followups, gpointer ignored, GtkWidget *widget)
{
  teaser_update (followups, g_object_get_data (G_OBJECT (widget), "busymate-parts"));
}

static void
teaser_parts_free (TeaserParts *parts)
{
  g_free (parts->title);
  g_free (parts);
}

/**
 * busymate_launcher_teaser_bubble_new:
 * @followups: the follow-ups object to follow
 * @title: (nullable): the small heading (your assistant's name); %NULL uses the object's "teaser-title"
 *
 * The newest unread message as a small card: a click opens the chat at it, the close control closes the card
 * and leaves the message unread (the badge stays). It shows nothing when there is nothing to show.
 *
 * Returns: (transfer none): the widget
 */
GtkWidget *
busymate_launcher_teaser_bubble_new (BusymateFollowups *followups, const char *title)
{
  TeaserParts *parts;
  GtkWidget *card, *box, *column;

  g_return_val_if_fail (BUSYMATE_IS_FOLLOWUPS (followups), NULL);
  ensure_css ();
  parts = g_new0 (TeaserParts, 1);
  parts->title = g_strdup (title);
  parts->heading = wrapped_label ("", "busymate-bubble-heading");
  parts->text = wrapped_label ("", "busymate-bubble-text");
  column = gtk_box_new (GTK_ORIENTATION_VERTICAL, 2);
  gtk_box_append (GTK_BOX (column), parts->heading);
  gtk_box_append (GTK_BOX (column), parts->text);
  gtk_widget_add_css_class (column, "busymate-bubble-body");
  parts->open = gtk_button_new ();
  gtk_widget_add_css_class (parts->open, "flat");
  gtk_button_set_child (GTK_BUTTON (parts->open), column);
  gtk_widget_set_hexpand (parts->open, TRUE);
  g_signal_connect_object (parts->open, "clicked", G_CALLBACK (busymate_followups_open_chat), followups, G_CONNECT_SWAPPED);
  parts->close = close_button (followups, G_CALLBACK (busymate_followups_dismiss_teaser));
  box = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 0);
  gtk_widget_add_css_class (box, "busymate-bubble");
  gtk_box_append (GTK_BOX (box), parts->open);
  gtk_box_append (GTK_BOX (box), parts->close);
  card = revealer_new (box);
  parts->revealer = card;
  gtk_widget_set_halign (card, GTK_ALIGN_END);
  g_object_set_data_full (G_OBJECT (card), "busymate-parts", parts, (GDestroyNotify) teaser_parts_free);
  g_signal_connect_object (followups, "unread-changed", G_CALLBACK (on_teaser_changed), card, 0);
  g_signal_connect_object (followups, "opener-changed", G_CALLBACK (on_teaser_changed), card, 0);
  teaser_update (followups, parts);
  return card;
}

/* ── opener bubbles ─────────────────────────────────────────────────────── */

typedef struct {
  GtkWidget *revealer;
  GtkWidget *stack;
  GPtrArray *steps;      /* GtkRevealer* of each bubble then the replies, shown one after the other */
  guint      timer;
  guint      next;
  char      *title;
  char      *current_id;
} OpenerParts;

static void
opener_parts_free (OpenerParts *parts)
{
  g_clear_handle_id (&parts->timer, g_source_remove);
  g_ptr_array_unref (parts->steps);
  g_free (parts->title);
  g_free (parts->current_id);
  g_free (parts);
}

static gboolean
reveal_next (gpointer data)
{
  OpenerParts *parts = data;

  if (parts->next < parts->steps->len)
    gtk_revealer_set_reveal_child (g_ptr_array_index (parts->steps, parts->next++), TRUE);
  if (parts->next >= parts->steps->len)
    {
      parts->timer = 0;
      return G_SOURCE_REMOVE;
    }
  return G_SOURCE_CONTINUE;
}

static GtkWidget *
step_revealer (GtkWidget *child, gboolean motion)
{
  GtkWidget *revealer = gtk_revealer_new ();

  gtk_revealer_set_transition_type (GTK_REVEALER (revealer),
                                    motion ? GTK_REVEALER_TRANSITION_TYPE_SLIDE_UP : GTK_REVEALER_TRANSITION_TYPE_NONE);
  gtk_revealer_set_transition_duration (GTK_REVEALER (revealer), motion ? 200 : 0);
  gtk_revealer_set_child (GTK_REVEALER (revealer), child);
  g_signal_connect (revealer, "notify::child-revealed", G_CALLBACK (on_child_revealed), NULL);
  gtk_widget_set_halign (revealer, GTK_ALIGN_END);
  return revealer;
}

static void
on_reply_clicked (GtkButton *button, BusymateFollowups *followups)
{
  busymate_followups_tap_opener_reply (followups, GPOINTER_TO_INT (g_object_get_data (G_OBJECT (button), "busymate-reply")));
}

static void
opener_rebuild (BusymateFollowups *followups, OpenerParts *parts)
{
  g_autoptr(BusymateOpener) opener = busymate_followups_get_opener (followups);
  g_autofree char *default_title = NULL;
  g_autofree char *dismiss = NULL;
  GtkWidget *child;
  gboolean motion = animations_enabled ();

  if (opener != NULL && g_strcmp0 (parts->current_id, opener->id) == 0 && gtk_revealer_get_reveal_child (GTK_REVEALER (parts->revealer)))
    return;
  g_clear_handle_id (&parts->timer, g_source_remove);
  g_ptr_array_set_size (parts->steps, 0);
  parts->next = 0;
  g_clear_pointer (&parts->current_id, g_free);
  if (opener == NULL)
    {
      gtk_revealer_set_reveal_child (GTK_REVEALER (parts->revealer), FALSE);
      return;
    }
  parts->current_id = g_strdup (opener->id);
  g_object_get (followups, "opener-title", &default_title, "dismiss-label", &dismiss, NULL);
  while ((child = gtk_widget_get_first_child (parts->stack)) != NULL)
    gtk_box_remove (GTK_BOX (parts->stack), child);
  for (guint i = 0; opener->messages != NULL && opener->messages[i] != NULL; i++)
    {
      const char *heading = parts->title != NULL ? parts->title : default_title;
      GtkWidget *column = gtk_box_new (GTK_ORIENTATION_VERTICAL, 2);
      GtkWidget *open = gtk_button_new ();
      GtkWidget *row = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 0);
      g_autofree char *spoken = i == 0 ? g_strdup_printf ("%s: %s", heading, opener->messages[i]) : g_strdup (opener->messages[i]);

      if (i == 0)
        gtk_box_append (GTK_BOX (column), wrapped_label (heading, "busymate-bubble-heading"));
      gtk_box_append (GTK_BOX (column), wrapped_label (opener->messages[i], "busymate-bubble-text"));
      gtk_widget_add_css_class (column, "busymate-bubble-body");
      gtk_widget_add_css_class (open, "flat");
      gtk_button_set_child (GTK_BUTTON (open), column);
      gtk_widget_set_hexpand (open, TRUE);
      set_name (open, spoken, NULL);
      g_signal_connect_object (open, "clicked", G_CALLBACK (busymate_followups_open_chat), followups, G_CONNECT_SWAPPED);
      gtk_widget_add_css_class (row, "busymate-bubble");
      gtk_box_append (GTK_BOX (row), open);
      if (i == 0)
        gtk_box_append (GTK_BOX (row), close_button (followups, G_CALLBACK (busymate_followups_dismiss_opener)));
      {
        GtkWidget *step = step_revealer (row, motion);

        gtk_box_append (GTK_BOX (parts->stack), step);
        g_ptr_array_add (parts->steps, step);
      }
    }
  if (opener->quick_replies != NULL && opener->quick_replies[0] != NULL)
    {
      /* One quick reply per line, right-aligned. (A GtkFlowBox measured two per line but was allocated one, so the
       * revealer was too short and the later replies were cut off.) */
      GtkWidget *flow = gtk_box_new (GTK_ORIENTATION_VERTICAL, 8);

      gtk_widget_set_halign (flow, GTK_ALIGN_END);
      for (guint i = 0; opener->quick_replies[i] != NULL; i++)
        {
          GtkWidget *reply = gtk_button_new_with_label (opener->quick_replies[i]);

          gtk_widget_add_css_class (reply, "busymate-reply");
          g_object_set_data (G_OBJECT (reply), "busymate-reply", GINT_TO_POINTER ((gint) i));
          g_signal_connect_object (reply, "clicked", G_CALLBACK (on_reply_clicked), followups, 0);
          gtk_widget_set_halign (reply, GTK_ALIGN_END);
          gtk_box_append (GTK_BOX (flow), reply);
        }
      {
        GtkWidget *step = step_revealer (flow, motion);

        gtk_box_append (GTK_BOX (parts->stack), step);
        g_ptr_array_add (parts->steps, step);
      }
    }
  gtk_revealer_set_reveal_child (GTK_REVEALER (parts->revealer), TRUE);
  /* Show the bubbles one after the other (all at once without animations), then the quick replies. */
  if (!motion)
    {
      for (guint i = 0; i < parts->steps->len; i++)
        gtk_revealer_set_reveal_child (g_ptr_array_index (parts->steps, i), TRUE);
      parts->next = parts->steps->len;
    }
  else
    {
      reveal_next (parts);
      if (parts->next < parts->steps->len)
        parts->timer = g_timeout_add (STAGGER_MS, reveal_next, parts);
    }
}

static void
on_opener_changed (BusymateFollowups *followups, gpointer ignored, GtkWidget *widget)
{
  opener_rebuild (followups, g_object_get_data (G_OBJECT (widget), "busymate-parts"));
}

/**
 * busymate_launcher_opener_bubbles_new:
 * @followups: the follow-ups object to follow
 * @title: (nullable): the small heading (your assistant's name); %NULL uses the object's "opener-title"
 *
 * The opener's messages as bubbles, then its quick replies, with a close control. A click on a bubble opens
 * the chat with the opener in the thread; a click on a reply does the same with the reply as the first
 * message; the close control closes the bubbles (the badge stays). It shows nothing without an opener.
 *
 * Returns: (transfer none): the widget
 */
GtkWidget *
busymate_launcher_opener_bubbles_new (BusymateFollowups *followups, const char *title)
{
  OpenerParts *parts;
  GtkWidget *scroller;

  g_return_val_if_fail (BUSYMATE_IS_FOLLOWUPS (followups), NULL);
  ensure_css ();
  parts = g_new0 (OpenerParts, 1);
  parts->title = g_strdup (title);
  parts->steps = g_ptr_array_new ();
  parts->stack = gtk_box_new (GTK_ORIENTATION_VERTICAL, 8);
  gtk_widget_set_halign (parts->stack, GTK_ALIGN_END);
  /* The scroller clips too: leave 20 px around the bubbles for their shadow and take it back with a negative margin. */
  gtk_widget_set_margin_top (parts->stack, 20);
  gtk_widget_set_margin_bottom (parts->stack, 20);
  gtk_widget_set_margin_start (parts->stack, 20);
  gtk_widget_set_margin_end (parts->stack, 20);
  scroller = gtk_scrolled_window_new ();
  gtk_widget_add_css_class (scroller, "busymate-scroll-room");
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scroller), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_propagate_natural_height (GTK_SCROLLED_WINDOW (scroller), TRUE);
  gtk_scrolled_window_set_max_content_height (GTK_SCROLLED_WINDOW (scroller), 520);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroller), parts->stack);
  parts->revealer = revealer_new (scroller);
  gtk_widget_set_halign (parts->revealer, GTK_ALIGN_END);
  g_object_set_data_full (G_OBJECT (parts->revealer), "busymate-parts", parts, (GDestroyNotify) opener_parts_free);
  g_signal_connect_object (followups, "opener-changed", G_CALLBACK (on_opener_changed), parts->revealer, 0);
  opener_rebuild (followups, parts);
  return parts->revealer;
}

/* ── all together ───────────────────────────────────────────────────────── */

/**
 * busymate_launcher_new:
 * @followups: the follow-ups object to follow
 * @title: (nullable): the bubbles' heading (your assistant's name)
 *
 * The opener bubbles and the follow-up bubble above the launcher button, trailing-aligned. Put it in the
 * bottom-right corner of your main window, for example as an overlay widget with halign and valign END.
 *
 * Returns: (transfer none): the widget
 */
GtkWidget *
busymate_launcher_new (BusymateFollowups *followups, const char *title)
{
  GtkWidget *box;

  g_return_val_if_fail (BUSYMATE_IS_FOLLOWUPS (followups), NULL);
  box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 12);
  gtk_widget_set_halign (box, GTK_ALIGN_END);
  gtk_widget_set_valign (box, GTK_ALIGN_END);
  gtk_box_append (GTK_BOX (box), busymate_launcher_opener_bubbles_new (followups, title));
  gtk_box_append (GTK_BOX (box), busymate_launcher_teaser_bubble_new (followups, title));
  gtk_box_append (GTK_BOX (box), busymate_launcher_button_new (followups));
  return box;
}
