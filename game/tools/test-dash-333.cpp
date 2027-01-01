#include "../Source/NightRelay/NRDashLayout.h"
#include <cstdlib>
#include <iostream>
#include <limits>

using NRDash::Layout;
using NRDash::P;
using NRDash::Projection;

static unsigned checks;
static void check(bool valid, int line) {
    if (!valid) {
        std::cerr << "FAIL test-dash.cpp line " << line << '\n';
        std::exit(1);
    }
    ++checks;
}
#define CHECK(expr) check((expr), __LINE__)

static void near(double actual, double expected) {
    CHECK(std::abs(actual - expected) < 1e-8);
}
static void point(P actual, double x, double y) {
    near(actual.x, x);
    near(actual.y, y);
}

static void viewport(int width, int height, double scale) {
    const Layout l(width, height);
    near(l.s, scale);
    near(l.w * scale, width);
    near(l.h * scale, height);
    // Radar is bottom-anchored. Check the visible rectangle in physical pixels.
    const double x0 = 26 * scale, x1 = 248 * scale;
    const double y0 = height - 162 * scale, y1 = height - 30 * scale;
    near(l.top() * scale, y0);
    CHECK(l.radarHit(x0 + 1, y0 + 1));
    CHECK(l.radarHit(x1 - 1, y1 - 1));
    CHECK(!l.radarHit(x0 - 1, y0 + 1));
    CHECK(!l.radarHit(x1 + 1, y1 - 1));
    CHECK(!l.radarHit(x0 + 1, y0 - 1));
    CHECK(!l.radarHit(x1 - 1, y1 + 1));
    // Top is slot 0, then clockwise. Hit each painted sector near both edges.
    const double cx = width * .5, cy = height * .5;
    const auto gear = [&](double angle, double radius) {
        const double a = angle * 3.141592653589793 / 180;
        return l.gearHit(cx + std::sin(a) * radius * scale, cy - std::cos(a) * radius * scale);
    };
    CHECK(l.gearHit(cx, cy) == -1);
    for (int i = 0; i < 6; ++i) {
        const int angle = 60 * i;
        CHECK(gear(angle, 107) == -1);
        CHECK(gear(angle, 109) == i);
        CHECK(gear(angle, 166) == i);
        CHECK(gear(angle - 28, 166) == i);
        CHECK(gear(angle + 28, 166) == i);
        CHECK(gear(angle, 225) == i);
        CHECK(gear(angle, 227) == -1);
    }
}

int main() {
    viewport(640, 360, .5);
    viewport(1024, 768, .8);
    viewport(1280, 720, 1);
    viewport(1366, 768, 768. / 720);
    viewport(1920, 1080, 1.5);
    viewport(1080, 1920, 1080. / 1280);
    viewport(3440, 1440, 2);
    viewport(3840, 2160, 3);
    viewport(7680, 4320, 4);
    near(Layout(0, 0).s, .2);
    // UE yaw 0 faces north, 90 faces east. Radar vectors use east and -north.
    for (const double span : {13500., 24500.}) {
        const Projection north(0, span), east(90, span), west(-90, span);
        point(north.project({0, -span / 2}), 0, -54);
        point(north.project({span, 0}), 108, 0);
        point(east.project({span / 2, 0}), 0, -54);
        point(east.project({0, -span}), -108, 0);
        point(west.project({0, -span}), 108, 0);
        point(Projection(540, span).project({0, span}), 0, -108);
        point(east.edge(east.project({0, -span * 3}), 9), -99, 0);
        point(north.edge({20, -35}), 20, -35);
        point(north.edge({202, -56}), 101, -28);
        point(north.edge({-20, 112}), -10, 56);
        P a{-200, 0}, b{200, 0};
        CHECK(north.clip(a, b));
        point(a, -108, 0); point(b, 108, 0);
        a = {-100, 100}; b = {100, -100};
        CHECK(north.clip(a, b));
        point(a, -63, 63); point(b, 63, -63);
        a = {-200, -64}; b = {200, -64};
        CHECK(!north.clip(a, b));
        a = {0, 0}; b = {std::numeric_limits<double>::quiet_NaN(), 0};
        CHECK(!north.clip(a, b));
    }
    near(NRDash::progress(0, 0, false), 0);
    near(NRDash::progress(1, 5, false), 0);
    near(NRDash::progress(3, 5, false), .5);
    CHECK(NRDash::progress(5, 5, false) < 1);
    near(NRDash::progress(5, 5, true), 1);
    std::cout << "PASS " << checks << " checks, 9 viewports, 6 sectors, 2 radar spans and race progress\n";
}
