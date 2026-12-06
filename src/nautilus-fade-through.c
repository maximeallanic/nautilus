/* nautilus-fade-through.c
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "nautilus-fade-through.h"

#include <adwaita.h>

/* The old listing fades out over the first FADE_THROUGH_SPLIT of the progress, the new one fades in over the rest
 * while it grows from FADE_THROUGH_SCALE to 1 about the centre of the host (MaterialFadeThrough and
 * FadeThroughProvider of Material Components: threshold 0.35, start scale 0.92). The progress is the default spatial
 * spring of Material 3 Expressive (stiffness 380, damping ratio 0.8), not clamped: its small overshoot is the growth
 * of the new listing, the opacities are clamped where they are drawn. Same law as AdwNavigationView.replace() and
 * GtkStack of the local libadwaita and GTK 4 patches. With reduced motion the two listings cross-fade. */
#define FADE_THROUGH_STIFFNESS 380
#define FADE_THROUGH_DAMPING_RATIO 0.8
#define FADE_THROUGH_SPLIT 0.35
#define FADE_THROUGH_SCALE 0.92

struct _NautilusFadeThrough
{
    GtkWidget *host;
    GtkWidget *content;
    AdwAnimation *animation;
    GdkPaintable *old_image;
    graphene_rect_t old_bounds;
    gboolean cross_fade;
};

NautilusFadeThrough *
nautilus_fade_through_new (GtkWidget *host)
{
    NautilusFadeThrough *self = g_new0 (NautilusFadeThrough, 1);

    self->host = host;

    return self;
}

static void
stop (NautilusFadeThrough *self)
{
    if (self->animation != NULL)
    {
        /* Skipping calls the done handler, which drops the old image. */
        adw_animation_skip (self->animation);
    }
}

void
nautilus_fade_through_free (NautilusFadeThrough *self)
{
    if (self == NULL)
    {
        return;
    }

    if (self->animation != NULL)
    {
        g_signal_handlers_disconnect_by_data (self->animation, self);
        g_clear_object (&self->animation);
    }
    g_clear_object (&self->old_image);
    g_free (self);
}

static void
animation_value_cb (double   value,
                    gpointer user_data)
{
    NautilusFadeThrough *self = user_data;

    gtk_widget_queue_draw (self->host);
}

static void
animation_done_cb (AdwAnimation *animation,
                   gpointer      user_data)
{
    NautilusFadeThrough *self = user_data;

    g_clear_object (&self->old_image);
    g_clear_object (&self->animation);
    self->content = NULL;
    gtk_widget_queue_draw (self->host);
}

/* gtk-m3e-page-transitions exists only in the local GTK 4: on any other GTK the property is absent and the
 * transition plays. gtk-enable-animations is honoured by AdwAnimation itself. */
static void
read_settings (GtkWidget *widget,
               gboolean  *enabled,
               gboolean  *reduced_motion)
{
    GtkSettings *settings = gtk_widget_get_settings (widget);
    GObjectClass *klass = G_OBJECT_GET_CLASS (settings);

    *enabled = TRUE;
    *reduced_motion = FALSE;

    if (g_object_class_find_property (klass, "gtk-m3e-page-transitions") != NULL)
    {
        g_object_get (settings, "gtk-m3e-page-transitions", enabled, NULL);
    }
    if (g_object_class_find_property (klass, "gtk-interface-reduced-motion") != NULL)
    {
        g_object_get (settings, "gtk-interface-reduced-motion", reduced_motion, NULL);
    }
}

void
nautilus_fade_through_start (NautilusFadeThrough *self,
                             GtkWidget           *content)
{
    g_autoptr (GtkWidgetPaintable) live = NULL;
    AdwAnimationTarget *target;
    AdwSpringParams *params;
    gboolean enabled;
    gboolean reduced_motion;

    read_settings (self->host, &enabled, &reduced_motion);

    if (!enabled ||
        !gtk_widget_get_mapped (self->host) ||
        !gtk_widget_get_mapped (content) ||
        gtk_widget_get_width (content) <= 0 ||
        gtk_widget_get_height (content) <= 0 ||
        !gtk_widget_compute_bounds (content, self->host, &self->old_bounds))
    {
        stop (self);
        return;
    }

    if (self->animation != NULL && self->old_image != NULL)
    {
        /* Interrupted by the next change (a keystroke of a search): what is on screen now is the two listings
         * half way through, so that is what fades out next, from full opacity, and nothing jumps. The host
         * paintable draws the host through our own snapshot, transition included. */
        g_autoptr (GtkWidgetPaintable) host_live = GTK_WIDGET_PAINTABLE (gtk_widget_paintable_new (self->host));
        GdkPaintable *current = gdk_paintable_get_current_image (GDK_PAINTABLE (host_live));

        stop (self);
        self->old_image = current;
        graphene_rect_init (&self->old_bounds, 0, 0, gtk_widget_get_width (self->host), gtk_widget_get_height (self->host));
    }
    else
    {
        stop (self);
        live = GTK_WIDGET_PAINTABLE (gtk_widget_paintable_new (content));
        self->old_image = gdk_paintable_get_current_image (GDK_PAINTABLE (live));
    }
    self->content = content;
    self->cross_fade = reduced_motion;

    target = adw_callback_animation_target_new (animation_value_cb, self, NULL);
    params = adw_spring_params_new (FADE_THROUGH_DAMPING_RATIO, 1, FADE_THROUGH_STIFFNESS);
    self->animation = adw_spring_animation_new (self->host, 0, 1, params, target);
    adw_spring_animation_set_clamp (ADW_SPRING_ANIMATION (self->animation), reduced_motion);
    g_signal_connect (self->animation, "done", G_CALLBACK (animation_done_cb), self);

    adw_animation_play (self->animation);
}

gboolean
nautilus_fade_through_snapshot (NautilusFadeThrough *self,
                                GtkSnapshot         *snapshot)
{
    double progress;
    double out_opacity;
    double in_opacity;
    double scale;
    float width;
    float height;
    GtkWidget *child;

    if (self == NULL || self->animation == NULL || self->old_image == NULL)
    {
        return FALSE;
    }

    progress = adw_animation_get_value (self->animation);
    out_opacity = 1 - CLAMP (progress / FADE_THROUGH_SPLIT, 0, 1);
    in_opacity = CLAMP ((progress - FADE_THROUGH_SPLIT) / (1 - FADE_THROUGH_SPLIT), 0, 1);
    scale = FADE_THROUGH_SCALE + (1 - FADE_THROUGH_SCALE) * progress;

    if (self->cross_fade)
    {
        out_opacity = 1 - CLAMP (progress, 0, 1);
        in_opacity = CLAMP (progress, 0, 1);
        scale = 1;
    }

    width = gtk_widget_get_width (self->host);
    height = gtk_widget_get_height (self->host);

    for (child = gtk_widget_get_first_child (self->host); child != NULL; child = gtk_widget_get_next_sibling (child))
    {
        gtk_snapshot_push_opacity (snapshot, in_opacity);
        gtk_snapshot_save (snapshot);
        gtk_snapshot_translate (snapshot, &GRAPHENE_POINT_INIT (width / 2, height / 2));
        gtk_snapshot_scale (snapshot, scale, scale);
        gtk_snapshot_translate (snapshot, &GRAPHENE_POINT_INIT (-width / 2, -height / 2));
        gtk_widget_snapshot_child (self->host, child, snapshot);
        gtk_snapshot_restore (snapshot);
        gtk_snapshot_pop (snapshot);
    }

    if (out_opacity > 0)
    {
        gtk_snapshot_push_opacity (snapshot, out_opacity);
        gtk_snapshot_save (snapshot);
        gtk_snapshot_translate (snapshot, &GRAPHENE_POINT_INIT (self->old_bounds.origin.x, self->old_bounds.origin.y));
        gdk_paintable_snapshot (self->old_image, snapshot, self->old_bounds.size.width, self->old_bounds.size.height);
        gtk_snapshot_restore (snapshot);
        gtk_snapshot_pop (snapshot);
    }

    return TRUE;
}
