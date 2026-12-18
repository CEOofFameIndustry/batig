#pragma once
#include <algorithm>
#include <array>
#include <cmath>

struct Vec {
    double x = 0, y = 0;
    Vec operator+(Vec b) const { return {x + b.x, y + b.y}; }
    Vec operator-(Vec b) const { return {x - b.x, y - b.y}; }
    Vec operator*(double k) const { return {x * k, y * k}; }
    double dot(Vec b) const { return x * b.x + y * b.y; }
    double norm() const { return std::sqrt(dot(*this)); }
    Vec normal() const { return {-y, x}; }
    Vec limit(double max) const {
        double len = norm();
        return len > max ? *this * (max / len) : *this;
    }
};
inline Vec direction(double a) {
    return {std::cos(a), std::sin(a)};
}

class Whip {
  public:
    static constexpr int n = 54;
    static constexpr double dt = 1. / 480;
    static constexpr double lengthFactor = .90;
    using Points = std::array<Vec, n + 1>;
    Points p{}, v{};
    Vec grip;
    double scale, length, angle, flash = 0;
    Vec crackAt, shockAt, shockDir;
    double wave = 0;
    int cracks = 0, booms = 0, swishes = 0;
    // Last 50 ms of actual tip travel, oldest first.
    struct Sample {
        Vec pos;
        double strength;
    };
    std::array<Sample, 25> trail{};
    double radius(int i) const { return scale * (0.85 + 5.2 * std::pow(1. - double(i) / n, 1.4)); }

    Whip(double width, double height, Vec mouse)
        : scale(.65 * std::clamp(std::min(width / 1580., height / 1080.), 0.45, 1.55)),
          length(12 * scale * lengthFactor), w(width), h(height) {
        grip = clampGrip(mouse);
        side = grip.x > w * .65 ? -1 : 1;
        angle = side > 0 ? -.80 : -pi + .80;
        p[0] = anchor();
        // Start with an unfurling arc, laying any excess length along the floor.
        for (int i = 1; i <= n; ++i) {
            double a = -.8 + 2.36 * (1 - std::exp(-i * .13));
            Vec d = direction(a);
            d.x *= side;
            if (p[i - 1].y + d.y * length > h - radius(i))
                d = {side, 0};
            p[i] = p[i - 1] + d * length;
            double r = radius(i) / scale;
            invMass[i] = 1 / (r * r + .55);
        }
        trail.fill({p[n], 0});
    }
    void flick(Vec pointerDelta = {}) {
        if (snap > 0 && !clickHit)
            return;
        Vec d = gesture + pointerDelta;
        if (d.norm() < 9 * scale)
            d = {grip.x > w - (64 * scale * lengthFactor + n * length) ? -1. : 1., 0};
        // Small aiming errors should still give a clean horizontal or vertical hit.
        if (std::abs(d.y) < .32 * std::abs(d.x))
            d.y = 0;
        if (std::abs(d.x) < .32 * std::abs(d.y))
            d.x = 0;
        strikeDir = d * (1 / d.norm());
        if (std::abs(strikeDir.x) > .1)
            side = strikeDir.x > 0 ? 1 : -1;
        strikeAngle = std::atan2(d.y, d.x);
        snap = .34;
        forwardPeak = 0;
        clickHit = false;
        stroke = flight = {};
        sweep = {};
        sinceRelease = 1;
    }
    void step(Vec target) {
        auto old = p;
        Vec delta = (clampGrip(target) - grip).limit(6200 * scale * dt);
        grip = grip + delta;
        Vec motion = delta * (1. / (scale * dt));
        gesture = gesture * (1 - dt / .075) + delta;
        double speed = motion.norm();
        double drive = smooth(speed / 850.);
        // Loosen normal swings slightly, keeping the brake at rest and on extreme swipes.
        double extraCurl = .10 * drive * (1 - smooth((speed - 3200) / 1500));
        // Limit extreme mouse jumps without towing the tip on normal strokes.
        double coupling = 28 * smooth((speed - 5000) / 1200);
        activity += (drive - activity) * (drive > activity ? .4 : .04);
        // Damped wrist; a button press first winds up, then pitches forward.
        double aim = -.80 + .58 * std::tanh((motion.y + .42 * side * motion.x) / 1000);
        if (side < 0)
            aim = -pi - aim;
        if (snap > 0) {
            snap = std::max(0., snap - dt);
            aim = strikeAngle - side * 1.12 * smooth((snap - .185) / .065);
        }
        double stiffness = snap > 0 ? 70 : 17 + 12 * activity;
        double damping = snap > 0 ? 1.6 : 2.;
        spin += dt * stiffness * (stiffness * std::remainder(aim - angle, 2 * pi) - damping * spin);
        angle = std::remainder(angle + spin * dt, 2 * pi);
        p[0] = anchor();

        for (int i = 1; i <= n; ++i) {
            double air = 1.35 + .00024 * v[i].norm() / radius(i);
            if (snap <= 0) {
                // Damp rotation most when the grip slows, without pulling links straight.
                Vec tangent = (p[i] - grip).normal();
                double rate = (v[i] - delta * (.55 / dt)).dot(tangent) /
                              std::max(tangent.dot(tangent), length * length);
                double brake =
                    2.5 - extraCurl + (1 - activity) * (3. + 14. * smooth(std::abs(rate) / 8.));
                v[i] = v[i] - tangent * (rate * dt * brake);
                air += 1. + 2.5 * (1 - activity);
                v[i] = v[i] + (delta - v[i] * dt) * (coupling * (1. - .65 * i / n));
            }
            v[i] = (v[i] + Vec{0, 2800 * scale * dt}) * (1 / (1 + dt * air));
            p[i] = p[i] + v[i] * dt;
        }
        bend();
        if (snap > 0)
            guideStrike();
        // Extra iterations only when the wrist reverses fast enough to
        // stretch a short link or when the screen edge obstructs a correction.
        for (int k = 0; k < 10; ++k) {
            constrainLengths();
            double maxSquared = 0;
            for (int i = 1; i <= n; ++i) {
                double r = radius(i);
                p[i].x = std::clamp(p[i].x, r, w - r);
                p[i].y = std::clamp(p[i].y, r, h - r);
                Vec offset = p[i] - p[i - 1];
                maxSquared = std::max(maxSquared, offset.dot(offset));
            }
            if (k >= 3 && maxSquared <= 1.02 * length * length)
                break;
        }
        for (int i = 1; i <= n; ++i) {
            Vec d = p[i] - p[i - 1];
            if (d.norm() > length * 1.02)
                p[i] = p[i - 1] + d.limit(length * 1.02);
        }
        for (int i = 0; i <= n; ++i) {
            v[i] = ((p[i] - old[i]) * (1 / dt)).limit(18000 * scale);
            if (!i)
                continue;
            double r = radius(i);
            if (p[i].y >= h - r || p[i].y <= r)
                bounce(v[i].y, v[i].x);
            if (p[i].x >= w - r || p[i].x <= r)
                bounce(v[i].x, v[i].y);
        }
        effects(motion, old[n], grip - delta);
    }

  private:
    static constexpr double pi = 3.141592653589793;
    double w, h, side, spin = 0, snap = 0, activity = 0;
    double airCooldown = 0, sinceRelease = 1;
    Vec gesture, strikeDir;
    struct Swing {
        Vec axis;
        double travel = 0, handPeak = 0, tipPeak = 0, outwardPeak = 0;
        bool returning = false;
    } stroke, flight;
    struct Sweep {
        double angle = 0, quiet = 1, handPeak = 0, tipPeak = 0;
        Vec lastMotion;
        bool fired = false, turning = false;
    } sweep;
    double strikeAngle = 0, forwardPeak = 0;
    bool clickHit = false;

    static double smooth(double t) {
        t = std::clamp(t, 0., 1.);
        return t * t * (3 - 2 * t);
    }

    void guideStrike() {
        // Send a shrinking loop down the lash. Blend its moving target into
        // the free simulation before solving lengths and edge contacts.
        double progress = std::clamp((.27 - snap) / .22, 0., 1.);
        double phase = std::min(1., progress + .70 * std::pow(std::max(0., progress - .74), 2));
        double front = .27 + .91 * phase * phase;
        double strength = .30 * smooth((.32 - snap) / .095) * smooth(snap / .025);
        Vec goal = p[0];
        double loopWidth = .40 - .27 * phase * phase;
        double turn = 2.15 + 3.17 * smooth(phase / .44) - 2.12 * smooth((phase - .58) / .37);
        double damping = .35 * smooth((.335 - snap) / .05) * (1 - smooth(phase / .38));
        double arch = 1.1 * (1 - smooth((phase - .48) / .48));
        for (int i = 1; i <= n; ++i) {
            double u = double(i) / n;
            double bendAngle = turn * std::clamp(.5 + (u - front) / (2 * loopWidth), 0., 1.);
            bendAngle -= arch * std::sin(pi * u);
            goal = goal + direction(strikeAngle + side * bendAngle) * length;
            Vec error = goal - p[i];
            p[i] = p[i] + (error * strength).limit(scale * (6 + 30 * phase)) - v[i] * (damping * dt);
        }
    }

    void hit(Vec point, Vec axis, bool sonic) {
        ++cracks;
        crackAt = point;
        flash = 1;
        if (sonic) {
            ++booms;
            shockAt = crackAt;
            shockDir = axis;
            wave = 1;
        }
    }

    // Track the tip relative to the moving grip, including the wind-up.
    // Signed increments cancel reversals and unwrap at the +/-pi boundary.
    void trackSweep(Vec motion, Vec oldTip, Vec oldGrip) {
        constexpr double trigger = 1.5 * pi;
        double speed = motion.norm();
        if (speed > 350) {
            if (sweep.quiet > .12 ||
                (sweep.fired && (sweep.quiet > .04 || motion.dot(sweep.lastMotion) < 0)))
                sweep = {};
            sweep.quiet = 0;
            sweep.lastMotion = motion;
        } else {
            sweep.quiet += dt;
        }
        if (sweep.quiet > .46 || sweep.fired)
            return;
        sweep.handPeak = std::max(sweep.handPeak, speed);
        sweep.tipPeak = std::max(sweep.tipPeak, v[n].norm() / scale);
        Vec a = oldTip - oldGrip, b = p[n] - grip;
        double before = sweep.angle;
        double stepAngle = std::atan2(a.normal().dot(b), a.dot(b));
        sweep.angle += stepAngle;
        sweep.turning =
            std::abs(sweep.angle) > pi && std::abs(sweep.angle) - std::abs(before) > 1.6 * dt;
        if (std::abs(before) >= trigger || std::abs(sweep.angle) < trigger || sweep.handPeak < 1350)
            return;

        // Intersect the segment with the 270-degree ray between physics ticks.
        double remaining = std::copysign(trigger, sweep.angle) - before;
        Vec ray = a * std::cos(remaining) + a.normal() * std::sin(remaining);
        double start = ray.normal().dot(a), end = ray.normal().dot(b);
        double t = start != end ? std::clamp(start / (start - end), 0., 1.) : 1.;
        Vec tangent = ray.normal() * std::copysign(1. / std::max(ray.norm(), 1.e-9), stepAngle);
        hit(oldTip + (p[n] - oldTip) * t, tangent, sweep.tipPeak > 8000 || sweep.handPeak > 4800);
        sweep.fired = true;
        stroke = flight = {};
    }

    // Keep the hand stroke and the wave travelling down the lash separate.
    // The tip often reaches its peak speed behind the grip, before it unfolds.
    void freeStrike(Vec motion) {
        sinceRelease += dt;
        double speed = motion.norm();
        Vec tip = v[n] * (1 / scale);
        // Use separate start and stop speeds so small fluctuations do not split a swipe.
        if (stroke.handPeak > 0 && (speed < 850 || motion.dot(stroke.axis) < 0)) {
            if (stroke.travel > 55 && stroke.handPeak > 1350) {
                flight = stroke;
                sinceRelease = 0;
            }
            stroke = {};
        }
        if (speed > 1050 || stroke.handPeak > 0) {
            if (stroke.handPeak == 0) {
                stroke.axis = motion * (1 / speed);
                stroke.returning = sinceRelease < .4 && motion.dot(flight.axis) < 0;
                // A quick reversal identifies the first movement as the wind-up.
                if (stroke.returning && !flight.returning)
                    flight = {};
            }
            Vec travel = stroke.axis * stroke.travel + motion * dt;
            stroke.travel = travel.norm();
            stroke.axis = travel * (1 / stroke.travel);
            stroke.handPeak = std::max(stroke.handPeak, speed);
            stroke.tipPeak = std::max(stroke.tipPeak, tip.dot(stroke.axis));
        }
        if (flight.handPeak == 0 || sinceRelease > .46)
            return;
        double forward = tip.dot(flight.axis);
        flight.tipPeak = std::max(flight.tipPeak, forward);
        if (!flight.returning && sinceRelease < .08)
            return;
        Vec reach = p[n] - p[0];
        double extension = reach.dot(flight.axis) / (n * length);
        bool atEdge = p[n].x <= radius(n) || p[n].x >= w - radius(n) || p[n].y <= radius(n) ||
                      p[n].y >= h - radius(n);
        if (extension <= 0)
            return;
        flight.outwardPeak = std::max(flight.outwardPeak, forward);
        // Use only the part ahead of the grip to time the end of a partial opening.
        bool slowing = flight.outwardPeak > 420 && forward < .32 * flight.outwardPeak;
        if (!atEdge) {
            if (forward <= 0 || extension < .08 || (extension < .86 && !slowing))
                return;
            // An unfolding loop can still be on its way to the 270-degree mark.
            if (sweep.turning && sinceRelease < .42)
                return;
        }
        if (flight.tipPeak > 4300 || (flight.handPeak > 2100 && flight.tipPeak > 1400)) {
            hit(p[n], flight.axis, flight.tipPeak > 8000 || flight.handPeak > 4800);
            sweep.fired = true;
            stroke = flight = {};
        }
    }

    void effects(Vec motion, Vec oldTip, Vec oldGrip) {
        airCooldown = std::max(0., airCooldown - dt);
        flash = std::max(0., flash - dt / .095);
        wave = std::max(0., wave - dt / .245);
        if (airCooldown == 0 && (motion.norm() > 1800 || snap > .18)) {
            ++swishes;
            airCooldown = .42;
        }
        double speed = v[n].norm() / scale;
        std::move(trail.begin() + 1, trail.end(), trail.begin());
        trail.back() = {p[n], std::clamp((speed - 2900) / 5300, 0., 1.)};
        if (snap > 0) {
            // A click owns its impact. A previous free swing cannot consume it.
            if (snap < .13)
                forwardPeak = std::max(forwardPeak, (v[n] - v[0]).dot(strikeDir) / scale);
            Vec reach = p[n] - p[0];
            bool unfolded = reach.dot(strikeDir) > .985 * n * length &&
                            std::abs(reach.dot(strikeDir.normal())) < .015 * n * length;
            // At the screen edge a clipped lash cannot reach full length.
            if (!clickHit && snap < .09 && (unfolded || snap <= .055)) {
                hit(p[n], strikeDir, forwardPeak > 8000);
                clickHit = true;
            }
            return;
        }
        trackSweep(motion, oldTip, oldGrip);
        if (!sweep.fired)
            freeStrike(motion);
    }
    std::array<double, n + 1> invMass{};
    Vec clampGrip(Vec q) const {
        double m = std::min(74 * scale, .48 * std::min(w, h));
        return {std::clamp(q.x, m, w - m), std::clamp(q.y, m, h - m)};
    }
    Vec anchor() const { return grip + direction(angle) * (64 * scale * lengthFactor); }
    static void bounce(double &normal, double &tangent) {
        tangent -= std::clamp(tangent, -.48 * std::abs(normal), .48 * std::abs(normal));
        normal *= std::abs(normal) > 70 ? -.20 : 0.;
    }
    void bend() {
        // Project signed joint angles, accounting for both adjoining lever arms.
        // The thick transition behind the grip is much stiffer than the fall.
        for (int i = 0; i < n; ++i) {
            Vec a = i ? p[i] - p[i - 1] : direction(angle) * length;
            Vec b = p[i + 1] - p[i];
            Vec ga = a.normal() * (1 / std::max(a.dot(a), .1));
            Vec gb = b.normal() * (1 / std::max(b.dot(b), .1));
            Vec mid = (ga + gb) * -1;
            double left = i ? invMass[i - 1] : 0;
            double denom = left * ga.dot(ga) + invMass[i] * mid.dot(mid) + invMass[i + 1] * gb.dot(gb);
            double theta = std::atan2(a.normal().dot(b), a.dot(b));
            double taper = 1. - double(i) / n;
            double strength = i == 0 ? .42 : .007 + .18 * taper * taper;
            double lambda = -strength * theta / std::max(denom, 1e-9);
            if (i)
                p[i - 1] = p[i - 1] + ga * (left * lambda);
            p[i] = p[i] + mid * (invMass[i] * lambda);
            p[i + 1] = p[i + 1] + gb * (invMass[i + 1] * lambda);
        }
    }
    void constrainLengths() {
        // Solve J M^-1 J^T lambda = -C for all segments together. Each row
        // only shares a mass with its two neighbors (tridiagonal system).
        Points axis{};
        std::array<double, n + 1> pivot{}, rhs{}, lower{};
        for (int i = 1; i <= n; ++i) {
            Vec d = p[i] - p[i - 1];
            double l = d.norm();
            axis[i] = l > 1e-6 ? d * (1 / l) : Vec{0, 1};
            lower[i] = -invMass[i - 1] * axis[i].dot(axis[i - 1]);
            double factor = i == 1 ? 0 : lower[i] / pivot[i - 1];
            pivot[i] = invMass[i] + invMass[i - 1] - lower[i] * factor;
            rhs[i] = length - l - factor * rhs[i - 1];
        }
        double next = 0;
        for (int i = n; i >= 1; --i) {
            double lambda = (rhs[i] - next) / pivot[i];
            next = lower[i] * lambda;
            p[i] = p[i] + axis[i] * (invMass[i] * lambda);
            p[i - 1] = p[i - 1] - axis[i] * (invMass[i - 1] * lambda);
        }
    }
};
