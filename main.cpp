#include "audio.hpp"
#include "draw.hpp"
#include <gtk-layer-shell.h>
#include <gtk/gtk.h>
#include <optional>

struct Overlay {
    GtkWidget *window = nullptr;
    std::optional<Whip> whip;
    Vec target{}, last{};
    int width = 0, height = 0;
    bool entered = false;
    gint64 previous = 0;
    double remaining = 0;

    void pointer(double x, double y) {
        target = {x, y};
        entered = true;
    }

    void damage() const {
        double x1 = whip->grip.x, x2 = x1, y1 = whip->grip.y, y2 = y1;
        auto include = [&](Vec a) {
            x1 = std::min(x1, a.x);
            x2 = std::max(x2, a.x);
            y1 = std::min(y1, a.y);
            y2 = std::max(y2, a.y);
        };
        for (auto a : whip->p)
            include(a);
        for (size_t j = 1; j < whip->trail.size(); ++j) {
            if (whip->trail[j].strength > 0) {
                include(whip->trail[j - 1].pos);
                include(whip->trail[j].pos);
            }
        }
        if (whip->wave > 0) {
            double extent = 245 * whip->scale;
            include(whip->shockAt - Vec{extent, extent});
            include(whip->shockAt + Vec{extent, extent});
        }
        if (whip->flash > 0)
            include(whip->crackAt);
        int pad = std::ceil(55 * whip->scale);
        gtk_widget_queue_draw_area(window, int(x1) - pad, int(y1) - pad, int(x2 - x1) + 2 * pad + 2,
                                   int(y2 - y1) + 2 * pad + 2);
    }

    void update(gint64 now) {
        int w = gtk_widget_get_allocated_width(window), h = gtk_widget_get_allocated_height(window);
        if (w < 100 || h < 100 || !entered)
            return;
        if (!whip || w != width || h != height) {
            width = w;
            height = h;
            whip.emplace(w, h, target);
            last = target;
            previous = now;
            remaining = 0;
            gtk_widget_queue_draw(window);
            return;
        }
        remaining += std::clamp((now - previous) * 1.e-6, 0., .05);
        previous = now;
        int steps = int(remaining / Whip::dt);
        if (!steps)
            return;
        remaining -= steps * Whip::dt;
        damage();
        int before = whip->cracks, booms = whip->booms, swishes = whip->swishes;
        for (int i = 1; i <= steps; ++i)
            whip->step(last + (target - last) * (double(i) / steps));
        last = target;
        if (!g_getenv("BATIG_SILENT")) {
            if (before != whip->cracks)
                playSound(booms != whip->booms ? Sound::Sonic : Sound::Crack);
            else if (swishes != whip->swishes)
                playSound(Sound::Wind);
        }
        damage();
    }

    void activate(GtkApplication *app) {
        if (window) {
            gtk_widget_destroy(window);
            return;
        }
        if (!gtk_layer_is_supported()) {
            g_printerr("Batig needs a Wayland compositor with layer-shell.\n");
            return;
        }
        window = gtk_application_window_new(app);
        auto layer = GTK_WINDOW(window);
        gtk_window_set_title(layer, "Батіг");
        gtk_widget_set_app_paintable(window, TRUE);
        gtk_widget_set_visual(window, gdk_screen_get_rgba_visual(gtk_widget_get_screen(window)));
        gtk_layer_init_for_window(layer);
        gtk_layer_set_namespace(layer, "batig");
        gtk_layer_set_layer(layer, GTK_LAYER_SHELL_LAYER_OVERLAY);
        gtk_layer_set_keyboard_mode(layer, GTK_LAYER_SHELL_KEYBOARD_MODE_NONE);
        gtk_layer_set_exclusive_zone(layer, -1);
        for (auto edge : {GTK_LAYER_SHELL_EDGE_TOP, GTK_LAYER_SHELL_EDGE_BOTTOM,
                          GTK_LAYER_SHELL_EDGE_LEFT, GTK_LAYER_SHELL_EDGE_RIGHT})
            gtk_layer_set_anchor(layer, edge, TRUE);
        gtk_widget_add_events(window,
                              GDK_POINTER_MOTION_MASK | GDK_ENTER_NOTIFY_MASK | GDK_BUTTON_PRESS_MASK);
        g_signal_connect(window, "destroy",
                         G_CALLBACK(+[](GtkWidget *, Overlay *self) { *self = Overlay{}; }), this);
        g_signal_connect(window, "enter-notify-event",
                         G_CALLBACK(+[](GtkWidget *, GdkEventCrossing *e, Overlay *self) -> gboolean {
                             self->pointer(e->x, e->y);
                             return TRUE;
                         }),
                         this);
        g_signal_connect(window, "motion-notify-event",
                         G_CALLBACK(+[](GtkWidget *, GdkEventMotion *e, Overlay *self) -> gboolean {
                             self->pointer(e->x, e->y);
                             return TRUE;
                         }),
                         this);
        g_signal_connect(
            window, "button-press-event",
            G_CALLBACK(+[](GtkWidget *widget, GdkEventButton *e, Overlay *self) -> gboolean {
                if (e->button == GDK_BUTTON_SECONDARY)
                    gtk_widget_destroy(widget);
                else if (e->button == GDK_BUTTON_PRIMARY && self->whip)
                    self->whip->flick(Vec{e->x, e->y} - self->last);
                return TRUE;
            }),
            this);
        g_signal_connect(window, "draw",
                         G_CALLBACK(+[](GtkWidget *, cairo_t *cr, Overlay *self) -> gboolean {
                             cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
                             cairo_paint(cr);
                             cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
                             if (self->whip)
                                 art::draw(cr, *self->whip);
                             return TRUE;
                         }),
                         this);
        gtk_widget_add_tick_callback(
            window,
            [](GtkWidget *, GdkFrameClock *clock, gpointer data) -> gboolean {
                static_cast<Overlay *>(data)->update(gdk_frame_clock_get_frame_time(clock));
                return G_SOURCE_CONTINUE;
            },
            this, nullptr);
        gtk_widget_show_all(window);
        auto cursor = gdk_cursor_new_for_display(gtk_widget_get_display(window), GDK_BLANK_CURSOR);
        gdk_window_set_cursor(gtk_widget_get_window(window), cursor);
        g_object_unref(cursor);
    }
};

int main(int argc, char **argv) {
    gdk_set_allowed_backends("wayland");
    Overlay overlay;
    auto app = gtk_application_new("ua.local.Batig", G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(app, "activate",
                     G_CALLBACK(+[](GtkApplication *a, Overlay *self) { self->activate(a); }),
                     &overlay);
    int result = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);
    return result;
}
