#pragma once
#include "physics.hpp"
#include <cairo.h>

namespace art {
inline void ink(cairo_t *c, int rgb, double alpha = 1) {
    cairo_set_source_rgba(c, (rgb >> 16) / 255., ((rgb >> 8) & 255) / 255., (rgb & 255) / 255., alpha);
}
inline void line(cairo_t *c, Vec a, Vec b, double width, int color, double alpha = 1) {
    ink(c, color, alpha);
    cairo_set_line_width(c, width);
    cairo_move_to(c, a.x, a.y);
    cairo_line_to(c, b.x, b.y);
    cairo_stroke(c);
}
inline void grip(cairo_t *c) {
    auto cylinder = [c](double x, double len, double r, bool brass) {
        auto grad = cairo_pattern_create_linear(0, -r, 0, r);
        auto stop = [grad](double at, int col) {
            cairo_pattern_add_color_stop_rgb(grad, at, (col >> 16) / 255., ((col >> 8) & 255) / 255.,
                                             (col & 255) / 255.);
        };
        stop(0, brass ? 0x825128 : 0x1f1012);
        stop(.19, brass ? 0xffdf94 : 0x8d5031);
        stop(.32, brass ? 0xfff6c7 : 0xa8633c);
        stop(.54, brass ? 0xd69a46 : 0x532619);
        stop(.84, brass ? 0x884622 : 0x291318);
        stop(1, brass ? 0xebaf58 : 0x582e22);
        cairo_rectangle(c, x, -r, len, 2 * r);
        cairo_set_source(c, grad);
        cairo_fill_preserve(c);
        cairo_pattern_destroy(grad);
        ink(c, 0x211116);
        cairo_set_line_width(c, 1.35);
        cairo_stroke(c);
    };
    cylinder(-26, 90, 7, false);
    for (int x = -21; x < 45; x += 7) {
        line(c, {x - 2., -6}, {x + 4., 6}, 2, 0x1b0c11, .88);
        line(c, {x - 1., -6}, {x + 5., 6}, .9, 0xe2a46a, .75);
        line(c, {x + 4., -6}, {x - 2., 6}, 1, 0x170910, .7);
    }
    cylinder(-29, 8, 9, true);
    cylinder(-19, 3, 7.4, true);
    cylinder(42, 3, 7.4, true);
    cylinder(47, 12, 8.6, true);
    cylinder(51, 4, 8.8, false);
    cylinder(61, 4, 7.1, true);
    cylinder(-34, 6, 6, false);
    cylinder(-36, 3, 4, true);
}

inline void airflow(cairo_t *c, const Whip &rope) {
    double s = rope.scale;
    for (size_t j = 1; j < rope.trail.size(); ++j) {
        const auto &a = rope.trail[j - 1], &b = rope.trail[j];
        double strength = b.strength * j / (rope.trail.size() - 1);
        if (strength < .02)
            continue;
        line(c, a.pos, b.pos, 12 * s * strength, 0x71dbff, .19 * strength);
        line(c, a.pos, b.pos, 3 * s * strength, 0xe8faff, .9 * strength);
    }
    if (rope.wave <= 0)
        return;
    cairo_save(c);
    cairo_translate(c, rope.shockAt.x, rope.shockAt.y);
    cairo_rotate(c, std::atan2(rope.shockDir.y, rope.shockDir.x));
    cairo_scale(c, s, s);
    double f = rope.wave, age = 1 - f;
    // An expanding pressure front with a softer echo behind the leading edge.
    double radius = 12 + 195 * (1 - f * f);
    cairo_save(c);
    cairo_translate(c, 28 * age, 0);
    cairo_scale(c, .78, 1);
    auto mist = cairo_pattern_create_radial(0, 0, 0, 0, 0, radius);
    cairo_pattern_add_color_stop_rgba(mist, 0, .7, .94, 1, .025 * f);
    cairo_pattern_add_color_stop_rgba(mist, .68, .4, .78, 1, .07 * f);
    cairo_pattern_add_color_stop_rgba(mist, .95, .8, .96, 1, .35 * f);
    cairo_pattern_add_color_stop_rgba(mist, 1, .9, 1, 1, 0);
    cairo_set_source(c, mist);
    cairo_arc(c, 0, 0, radius, 0, 6.284);
    cairo_fill(c);
    cairo_pattern_destroy(mist);
    auto arc = [&](double r, double angle, double width, int color, double alpha) {
        ink(c, color, alpha * f);
        cairo_set_line_width(c, width);
        cairo_arc(c, 0, 0, r, -angle, angle);
        cairo_stroke(c);
    };
    arc(radius, 3.142, 4, 0x245777, .38);
    arc(radius, 3.142, 2, 0xb5edff, .75);
    arc(radius, 1.38, 3.5, 0xffffff, 1);
    arc(radius * .73, 1.85, 1.8, 0xc3f5ff, .62);
    cairo_restore(c);

    // Twin vapor sheets open behind the direction of travel.
    for (int side : {-1, 1}) {
        cairo_save(c);
        cairo_scale(c, 1, side);
        double x = 14 + age * 64, span = 80 + age * 85;
        auto cone = cairo_pattern_create_linear(x, 0, x - span, 0);
        cairo_pattern_add_color_stop_rgba(cone, 0, 1, 1, 1, .95 * f);
        cairo_pattern_add_color_stop_rgba(cone, .6, .63, .9, 1, .38 * f);
        cairo_pattern_add_color_stop_rgba(cone, 1, .52, .83, 1, 0);
        cairo_set_source(c, cone);
        cairo_move_to(c, x, 0);
        cairo_curve_to(c, x - 12, span * .34, x - span * .52, span * .59, x - span, span * .76);
        cairo_line_to(c, x - span, span * .24);
        cairo_close_path(c);
        cairo_fill(c);
        cairo_pattern_destroy(cone);
        for (int i = 0; i < 9; ++i) {
            double spread = .17 + .78 * std::abs(std::sin(i * 7.9 + side * .5));
            double size = .15 + .35 * std::abs(std::cos(i * 5.7 + side));
            double travel = (.4 + .5 * age + .38 * std::abs(std::sin(i * 2.7))) * span;
            Vec ray = direction(-spread);
            Vec start = Vec{x, 0} - ray * travel;
            Vec end = start - ray * (span * size);
            auto vapor = cairo_pattern_create_linear(start.x, start.y, end.x, end.y);
            cairo_pattern_add_color_stop_rgba(vapor, 0, 1, 1, 1, .85 * f * f);
            cairo_pattern_add_color_stop_rgba(vapor, 1, .55, .83, 1, 0);
            cairo_set_source(c, vapor);
            cairo_set_line_width(c, 1.7);
            cairo_move_to(c, start.x, start.y);
            cairo_line_to(c, end.x, end.y);
            cairo_stroke(c);
            cairo_pattern_destroy(vapor);
        }
        cairo_restore(c);
    }
    cairo_restore(c);
}

inline void draw(cairo_t *c, const Whip &rope) {
    cairo_save(c);
    cairo_set_line_cap(c, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(c, CAIRO_LINE_JOIN_ROUND);
    const auto &p = rope.p;
    double s = rope.scale;
    airflow(c, rope);
    // Interpolate between link midpoints so that the plait follows each bend.
    constexpr int end = Whip::n * 4;
    std::array<Vec, end + 1> path{}, normal{};
    std::array<double, end + 1> radii{};
    for (int j = 0; j <= end; ++j) {
        int i = (j + 2) / 4;
        double t = (j + 2) % 4 * .25;
        Vec a = i ? (p[i - 1] + p[i]) * .5 : p[i];
        Vec b = i < Whip::n ? (p[i] + p[i + 1]) * .5 : p[i];
        path[j] = a * ((1 - t) * (1 - t)) + p[i] * (2 * t * (1 - t)) + b * (t * t);
        Vec d = (p[i] - a) * (1 - t) + (b - p[i]) * t;
        normal[j] = d.normal() * (1 / std::max(.001, d.norm()));
        radii[j] = rope.radius(i);
    }
    // Draw continuous layers, so the narrow end has no dark seams.
    auto stroke = [&](int start, int stop, double offset, double width, double extra, int color,
                      Vec shift = Vec{}, double alpha = 1.) {
        ink(c, color, alpha);
        for (int j = start; j < stop; j += 4) {
            int last = std::min(j + 4, stop);
            cairo_set_line_width(c, radii[(j + last) / 2] * width + extra * s);
            for (int k = j; k <= last; ++k) {
                Vec point = path[k] + normal[k] * (offset * radii[k]) + shift;
                if (k == j)
                    cairo_move_to(c, point.x, point.y);
                else
                    cairo_line_to(c, point.x, point.y);
            }
            cairo_stroke(c);
        }
    };
    stroke(0, end, 0, 2, 2, 0x0f0710, {1.6 * s, 2.3 * s}, .32);
    stroke(0, end, 0, 2, 1.7, 0x21141a);
    stroke(0, end - 40, 0, 2, 0, 0x71371f);
    stroke(0, end - 40, -.37, .87, 0, 0xbd6a35);
    stroke(0, end - 40, -.65, .23, 0, 0xffd195);
    stroke(end - 40, end, 0, 2, 0, 0xe5ad66);
    stroke(end - 40, end, -.37, .87, 0, 0xffebbc);
    for (int j = 1; j <= end - 40; ++j) {
        double r = radii[j];
        Vec a = path[j - 1], b = path[j], u = normal[j - 1] * r;
        Vec m = (a + b) * .5;
        line(c, a - u * .85, b, .23 * r, 0x381318, .8);
        line(c, b, a + u * .85, .23 * r, 0x31121a, .85);
        line(c, m - u * .78, b - u * .28, .15 * r, 0xfac585, .75);
    }
    stroke(end - 13, end - 9, 0, 0, 3.8, 0xffb22a);
    stroke(end - 9, end, 0, 0, 1.9, 0xff5530);
    cairo_save(c);
    cairo_translate(c, rope.grip.x, rope.grip.y);
    cairo_rotate(c, rope.angle);
    cairo_scale(c, s * Whip::lengthFactor, s);
    grip(c);
    cairo_restore(c);

    if (rope.flash > 0) {
        double f = rope.flash;
        for (int i = 0; i < 9; ++i) {
            Vec d = direction(i * 2.39996) * s;
            Vec a = rope.crackAt + d * (3 + 30 * (1 - f));
            Vec b = a + d * ((i % 3 == 0 ? 33 : 14) * f);
            line(c, a, b, 3.7 * s, 0xff7124, .9 * f);
            line(c, a, b, 1.8 * s, 0xfffadc, f);
        }
    }
    cairo_restore(c);
}
} // namespace art
