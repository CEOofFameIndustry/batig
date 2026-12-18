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

// Measure the angular span after the mouse stops, unwrapping at +/- pi.
static void checkFollowThrough() {
    const Vec origin{960, 505};
    for (Vec axis : {Vec{1, 0}, Vec{-1, 0}, Vec{0, -1}, Vec{0, 1}}) {
        Whip w(1920, 1080, origin);
        for (int i = 0; i < 960; ++i)
            w.step(origin);
        for (int i = 0; i < 40; ++i)
            w.step(origin - axis * (4. * i));
        for (int i = 0; i < 70; ++i)
            w.step(origin + axis * (-160. + 7. * i));
        Vec stop = w.grip;
        double rotation = 0, low = 0, high = 0;
        for (int i = 0; i < 720; ++i) {
            Vec from = w.p.back() - stop;
            w.step(stop);
            check(w);
            Vec to = w.p.back() - stop;
            rotation += std::atan2(from.normal().dot(to), from.dot(to));
            low = std::min(low, rotation);
            high = std::max(high, rotation);
        }
        std::printf("Swipe (%g,%g): %.0f degrees after stop, %d crack(s)\n", axis.x, axis.y,
                    (high - low) * 180 / 3.14159265, w.cracks);
        assert(high - low < 4.0);
        assert(w.cracks == 1);
        if (axis.x != 0)
            assert(w.booms == 1);
    }
}

static void checkSweepImpact() {
    const Vec center{960, 505};
    const double pi = std::acos(-1.);
    for (double sign : {-1., 1.}) {
        Whip w(1920, 1080, center);
        for (int i = 0; i < 960; ++i)
            w.step(center);
        double angle = 0;
        Vec target = center;
        int hitStep = -1;
        for (int i = 0; i < 380; ++i) {
            if (i < 65)
                target = center - Vec{sign * 6 * i, 0};
            else if (i < 145)
                target = center + Vec{sign * (-384 + 7 * (i - 65)), 0};
            Vec tip = w.p.back(), grip = w.grip, a = tip - grip;
            w.step(target);
            Vec b = w.p.back() - w.grip;
            if (i == 0)
                continue; // The first sample is stationary.
            double before = angle;
            angle += std::atan2(a.normal().dot(b), a.dot(b));
            if (hitStep < 0 && std::abs(angle) < 1.5 * pi)
                assert(w.cracks == 0);
            if (w.flash == 1) {
                assert(i >= 65 && hitStep < 0 && w.booms == 1);
                hitStep = i;
                Vec travel = w.p.back() - tip;
                double t = (w.crackAt - tip).dot(travel) / travel.dot(travel);
                assert(t >= 0 && t <= 1);
                Vec ray = w.crackAt - (grip + (w.grip - grip) * t);
                double atHit = before + std::atan2(a.normal().dot(ray), a.dot(ray));
                assert(std::abs(atHit + sign * 1.5 * pi) < 1e-7);
                assert((w.shockAt - w.crackAt).norm() < 1e-6);
            }
        }
        assert(hitStep > 0 && w.cracks == 1 && std::abs(angle) > 2 * pi);
        std::printf("Sweep: hit at %.0f degrees, continued to %.0f degrees\n", -sign * 270,
                    angle * 180 / pi);
    }
}

static void checkImpactTiming() {
    const Vec center{960, 505};
    for (int k = 0; k < 8; ++k) {
        Vec axis = direction(k * std::acos(-1.) / 4);
        Whip w(1920, 1080, center);
        for (int i = 0; i < 480; ++i)
            w.step(center);
        // A fast backswing can send the tip over the sound threshold behind the grip.
        for (int i = 0; i < 17; ++i)
            w.step(center - axis * (7. * i));
        for (int i = 0; i < 40; ++i)
            w.step(center + axis * (-120. + 7. * i));
        assert(w.cracks == 0 && w.booms == 0 && w.flash == 0);
        Vec stop = w.grip;
        for (int i = 0; i < 280; ++i) {
            w.step(stop);
            if (w.flash == 1) {
                // A three-quarter turn may hit between two steps. A short
                // throw still fires at the forward tip as the loop opens.
                if ((w.crackAt - w.p.back()).norm() < 1e-6)
                    assert((w.p.back() - w.p[0]).dot(axis) > 0);
                else
                    assert((w.crackAt - w.p.back()).norm() <= w.v.back().norm() * Whip::dt + .001);
                if (w.wave == 1)
                    assert((w.shockAt - w.crackAt).norm() < .001);
            }
        }
        assert(w.cracks == 1);
    }

    // Two strikes closer together than the old 380 ms effect cooldown.
    Whip click(1920, 1080, center);
    for (int shot = 0; shot < 2; ++shot) {
        click.flick({30, 0});
        for (int i = 0; i < 145; ++i) {
            click.step(center);
            if (i < 118)
                assert(click.cracks == shot);
        }
        assert(click.cracks == shot + 1 && click.booms == shot + 1);
        assert((click.crackAt - center).x > 400);
    }
    // A clipped lash cannot reach the nominal length.
    Vec edge{1840, 530};
    Whip clipped(1920, 1080, edge);
    clipped.flick({30, 0});
    for (int i = 0; i < 240; ++i) {
        clipped.step(edge);
        if (i < 118)
            assert(!clipped.cracks);
    }
    assert(clipped.cracks == 1);
    puts("Impact timing passed for reversals, repeat clicks and screen edge.");
}

// Bending along the lash is independent of revolving around the handle.
static void checkCurl(bool click) {
    Vec origin{900, 490};
    Whip w(1920, 1080, origin);
    for (int i = 0; i < 960; ++i)
        w.step(origin);
    if (click)
        w.flick();
    int curled = 0;
    for (int i = 0; i < 145; ++i) {
        w.step(click ? origin : origin + Vec{150 * std::sin(i * .027), 115 * (std::cos(i * .027) - 1)});
        check(w);
        double bend = 0;
        for (int k = 1; k < Whip::n; ++k) {
            Vec a = w.p[k] - w.p[k - 1], b = w.p[k + 1] - w.p[k];
            bend += std::atan2(a.normal().dot(b), a.dot(b));
        }
        if (std::abs(bend) > 4.2)
            ++curled;
    }
    std::printf("%s curl over 240 degrees for %.0f ms\n", click ? "Click" : "Mouse",
                1000 * curled * Whip::dt);
    assert(curled >= (click ? 35 : 15));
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
    checkFollowThrough();
    checkImpactTiming();
    checkSweepImpact();
    checkCurl(false);
    checkCurl(true);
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
