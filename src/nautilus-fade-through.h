/* nautilus-fade-through.h
 *
 * Fade through between two listings of the same view: the old one fades out over the first part of the
 * progress, the new one fades in over the rest while it grows (Material fade through).
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <gtk/gtk.h>

G_BEGIN_DECLS

typedef struct _NautilusFadeThrough NautilusFadeThrough;

NautilusFadeThrough *nautilus_fade_through_new (GtkWidget *host);
void                 nautilus_fade_through_free (NautilusFadeThrough *self);

/* Keeps what @content shows now and plays the transition towards what it will show next. Call it just before the
 * content is replaced. Does nothing when the host is not on screen or when the user turned animations off. */
void                 nautilus_fade_through_start (NautilusFadeThrough *self,
                                                  GtkWidget           *content);

/* Snapshot of the host. Returns FALSE when no transition runs: the caller draws as usual. */
gboolean             nautilus_fade_through_snapshot (NautilusFadeThrough *self,
                                                     GtkSnapshot         *snapshot);

G_END_DECLS
