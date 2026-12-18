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
        if (snap > 0)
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
        snap = .32;
        forwardPeak = 0;
        pending = 0;
    }
    void step(Vec target) {
        auto old = p;
        Vec delta = (clampGrip(target) - grip).limit(6200 * scale * dt);
        grip = grip + delta;
        Vec motion = delta * (1. / (scale * dt));
        gesture = gesture * (1 - dt / .075) + delta;
        // Damped wrist; a button press first winds up, then pitches forward.
        double aim = -.80 + .58 * std::tanh((motion.y + .42 * side * motion.x) / 1000);
        if (side < 0)
            aim = -pi - aim;
        if (snap > 0) {
            snap = std::max(0., snap - dt);
            aim = strikeAngle - side * 1.12 * smooth((snap - .185) / .065);
        }
        double stiffness = snap > 0 ? 70 : 41;
        spin += dt * stiffness * (stiffness * std::remainder(aim - angle, 2 * pi) - 1.6 * spin);
        angle = std::remainder(angle + spin * dt, 2 * pi);
        p[0] = anchor();

        for (int i = 1; i <= n; ++i) {
            double air = 1.35 + .00024 * v[i].norm() / radius(i);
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
        effects(motion.norm());
    }

  private:
    static constexpr double pi = 3.141592653589793;
    double w, h, side, spin = 0, snap = 0, cooldown = 0;
    double airCooldown = 0, waveCooldown = 0, windup = 0, pending = 0;
    Vec pendingAt, gesture, strikeDir;
    double strikeAngle = 0, forwardPeak = 0;

    static double smooth(double t) {
        t = std::clamp(t, 0., 1.);
        return t * t * (3 - 2 * t);
    }

    void guideStrike() {
        // Send a shrinking loop down the lash. Blend its moving target into
        // the free simulation before solving lengths and edge contacts.
        double phase = std::clamp((.25 - snap) / .18, 0., 1.);
        double front = .04 + 1.12 * phase * phase;
        double strength = .30 * smooth((.285 - snap) / .09) * smooth(snap / .025);
        Vec goal = p[0];
        double loopWidth = .20 - .13 * phase;
        double turn = 1.95 + 1.05 * smooth(phase / .78);
        for (int i = 1; i <= n; ++i) {
            double bendAngle = turn * smooth(.5 + (double(i) / n - front) / (2 * loopWidth));
            goal = goal + direction(strikeAngle + side * bendAngle) * length;
            Vec error = goal - p[i];
            double damping = .28 * smooth((.305 - snap) / .05) * (1 - smooth(phase / .38));
            p[i] = p[i] + (error * strength).limit(scale * (6 + 30 * phase)) - v[i] * (damping * dt);
        }
    }

    void effects(double handSpeed) {
        cooldown = std::max(0., cooldown - dt);
        waveCooldown = std::max(0., waveCooldown - dt);
        airCooldown = std::max(0., airCooldown - dt);
        windup = std::max(0., windup - dt);
        flash = std::max(0., flash - dt / .095);
        wave = std::max(0., wave - dt / .245);
        if (handSpeed > 1350 || snap > 0)
            windup = .34;
        if (airCooldown == 0 && (handSpeed > 1800 || snap > .18)) {
            ++swishes;
            airCooldown = .42;
        }
        double speed = v[n].norm() / scale;
        std::move(trail.begin() + 1, trail.end(), trail.begin());
        trail.back() = {p[n], std::clamp((speed - 2900) / 5300, 0., 1.)};
        bool overtaking = speed > 1.25 * v[0].norm() / scale;
        // Ignore the return stroke. The crack belongs at the forward end.
        if (snap > 0) {
            Vec reach = p[n] - p[0];
            if (reach.dot(strikeDir) < .85 * n * length)
                return;
            forwardPeak = std::max(forwardPeak, v[n].dot(strikeDir) / scale);
            if (reach.dot(strikeDir) < .985 * n * length ||
                std::abs(reach.dot(strikeDir.normal())) > .015 * n * length)
                return;
            speed = forwardPeak;
            overtaking = speed > 1.25 * v[0].norm() / scale;
        }
        // Let a fast tip build to a sonic crack before playing a softer one.
        if (speed > 8000 && overtaking && windup > 0 && waveCooldown == 0) {
            shockAt = crackAt = p[n];
            shockDir = snap > 0 ? strikeDir : v[n] * (1. / v[n].norm());
            wave = flash = 1;
            ++booms;
            ++cracks;
            waveCooldown = .38;
            cooldown = .28;
            pending = 0;
        } else if (pending > 0) {
            pending -= dt;
            if (pending <= 0) {
                ++cracks;
                crackAt = pendingAt;
                flash = 1;
                cooldown = .22;
            }
        } else if (speed > 5200 && overtaking && windup > 0 && cooldown == 0) {
            pendingAt = p[n];
            pending = .025;
        }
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
