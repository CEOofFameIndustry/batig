#include "audio.hpp"
#include "draw.hpp"
#include <cassert>
#include <cstdio>
#include <string_view>

static void check(const Whip &whip) {
    for (int i = 1; i <= Whip::n; ++i) {
        auto point = whip.p[i];
        assert(std::isfinite(whip.v[i].norm()));
        assert(point.x >= whip.radius(i) && point.x <= 1920 - whip.radius(i));
        assert(point.y >= whip.radius(i) && point.y <= 1080 - whip.radius(i));
        double len = (point - whip.p[i - 1]).norm();
        assert(len < whip.length * 1.021);
    }
}

static void preview() {
    auto surface = cairo_image_surface_create(CAIRO_FORMAT_RGB24, 640, 420);
    auto c = cairo_create(surface);
    art::ink(c, 0x25313c);
    cairo_paint(c);
    Vec grip{800, 490};
    Whip whip(1920, 1080, grip);
    for (int i = 0; i < 960; ++i)
        whip.step(grip);
    whip.flick();
    for (int i = 0; i < 480 && !whip.booms; ++i)
        whip.step(grip);
    assert(whip.booms == 1);
    for (int i = 0; i < 19; ++i)
        whip.step(grip);
    cairo_translate(c, 320 - (grip.x + whip.shockAt.x) / 2, 210 - (grip.y + whip.shockAt.y) / 2);
    art::draw(c, whip);
    cairo_destroy(c);
    auto status = cairo_surface_write_to_png(surface, "preview.png");
    assert(status == CAIRO_STATUS_SUCCESS);
    cairo_surface_destroy(surface);
}

int main(int argc, char **argv) {
    if (argc > 1 && std::string_view(argv[1]) == "--preview")
        preview();
    Vec base{800, 300};
    Whip whip(1920, 1080, base);
    assert(std::abs(whip.scale - .65) < 1e-9);
    assert(std::abs(whip.length * Whip::n - 379.08) < 1e-6);
    double peak = 0, error = 0;
    for (int i = 0; i < 480 * 8; ++i) {
        whip.step(base);
        check(whip);
        for (int j = 1; j <= Whip::n; ++j)
            error = std::max(error, std::abs((whip.p[j] - whip.p[j - 1]).norm() - whip.length));
    }
    std::printf("Rest: %.1f px/s, maximum length error %.5f px\n", whip.v.back().norm(), error);
    assert(whip.cracks == 0 && whip.v.back().norm() < 50 && error < .01);
    assert(whip.p.back().y > base.y + 440 * whip.scale);
    whip.flick();
    for (int i = 0; i < 480; ++i) {
        whip.step(base);
        check(whip);
        peak = std::max(peak, whip.v.back().norm());
    }
    std::printf("Wrist flick: %.0f px/s, %d cracks\n", peak, whip.cracks);
    assert(whip.cracks > 0 && whip.booms == 1 && whip.swishes == 1);
    assert(whip.wave == 0 && whip.flash == 0);
    int booms = whip.booms;
    int count = whip.cracks;
    for (int i = 0; i < 480; ++i) {
        whip.step(base + Vec{330 * std::sin(.035 * i), 130 * std::sin(.015 * i)});
        check(whip);
    }
    assert(whip.cracks > count);
    assert(whip.booms > booms);
    assert(std::abs(whip.shockDir.norm() - 1) < 1e-6);
    for (Vec aim : {Vec{1, 0}, Vec{-1, 0}, Vec{0, 1}, Vec{0, -1}, Vec{.8, -.6}, Vec{-.6, .8}}) {
        Vec origin{960, 540};
        Whip strike(1920, 1080, origin);
        for (int i = 0; i < 40; ++i)
            strike.step(origin + aim * i);
        origin = origin + aim * 39;
        strike.flick();
        for (int i = 0; i < 145; ++i) {
            strike.step(origin);
            check(strike);
        }
        Vec end = strike.p.back() - origin;
        assert(end.dot(aim) > 416 && std::abs(end.dot(aim.normal())) < 1);
        assert(strike.booms == 1 && strike.shockDir.dot(aim) > .999);
        assert((strike.shockAt - strike.p.back()).norm() < 8);
    }
    Whip gentle(1920, 1080, base);
    for (int i = 0; i < 1440; ++i)
        gentle.step(base + Vec{90 * std::sin(.004 * i), 30 * std::sin(.01 * i)});
    assert(!gentle.booms && !gentle.swishes && !gentle.cracks);
    for (auto sound : {Sound::Wind, Sound::Crack, Sound::Sonic}) {
        double maxSample = 0;
        for (float sample : synthesize(sound)) {
            assert(std::isfinite(sample));
            maxSample = std::max(maxSample, std::abs(double(sample)));
        }
        std::printf("Sound %d peak: %.3f\n", int(sound), maxSample);
        assert(maxSample > .01 && maxSample < .19);
    }
    for (Vec edge : {Vec{0, 0}, Vec{1920, 1080}, Vec{0, 1080}, Vec{1920, 0}}) {
        Whip other(1920, 1080, edge);
        for (int i = 0; i < 960; ++i) {
            if (i == 240)
                other.flick();
            other.step(i < 600 ? edge : base);
            check(other);
        }
    }
    puts("Motion and boundary checks passed.");
}
