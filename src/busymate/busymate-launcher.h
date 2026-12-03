/* Busymate AI SDK for Linux — the built-in GTK4 launcher: a round chat button with a count badge, the
 * follow-up bubble and the opener bubbles. Plain GTK4 (no libadwaita): they follow the theme (light and
 * dark), the animations setting and the accessibility tree. Prefer your own UI? Draw it from the
 * signals of BusymateFollowups and call busymate_followups_open_chat().
 */
#pragma once

#if !defined(BUSYMATE_INSIDE) && !defined(BUSYMATE_COMPILATION)
#error "Only <busymate/busymate.h> can be included directly."
#endif

#include <gtk/gtk.h>
#include <busymate/busymate-followups.h>

G_BEGIN_DECLS

GtkWidget *busymate_launcher_button_new      (BusymateFollowups *followups);
GtkWidget *busymate_launcher_teaser_bubble_new        (BusymateFollowups *followups,
                                              const char        *title);
GtkWidget *busymate_launcher_opener_bubbles_new       (BusymateFollowups *followups,
                                              const char        *title);
GtkWidget *busymate_launcher_new             (BusymateFollowups *followups,
                                              const char        *title);

G_END_DECLS
