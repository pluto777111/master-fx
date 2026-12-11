// Master FX's screen: random knobs, music and silence on every page. Every
// frame must be one the OP-XY will draw, with nothing off the screen.
#include <initializer_list>
#include "ott_filter/firmware_runtime.hpp"
#include "ott_filter/screen_fx.hpp"
#include <cstdio>
#include <cstdlib>
using namespace ott;
namespace fx = ott::screen_fx;
using Frame = opxy::draw::Frame<fx::outlines, fx::points, fx::node_total, fx::text_total, 1>;

static void text(Frame& f, u32 slot, i32 x, i32 y, const char* t) { opxy::draw::text(f, slot, x * 1024, y * 1024, 1024, t); }

// Puts the page's own text, markers and notches where ott_insert.cpp does.
static void page(Frame& f, const Panel& p) {
    for (auto& t : f.texts) if (!t.scale) t.scale = 1024;
    text(f, 0, 14, 30, "MASTER FX  OTT Drum");
    for (u32 i = 0; i < 4; ++i) {
        const i32 x = 14 + 117 * i;
        const bool other = p.alternate[i];
        text(f, 3 + i, x, p.options ? 105 : 92, p.options ? p.encoders[i].label : other ? "" : p.primary[i].label);
        text(f, 7 + i, x, 92, other ? p.primary[i].label : "");
        text(f, 11 + i, x, 150, !p.options && other ? p.secondary[i].label : "");
        text(f, 15 + i, x, 150, !p.options && !other ? p.secondary[i].label : "");
        opxy::draw::place(f, i, (x + 50) * 1024, 114 * 1024, 1024, 0, opxy::draw::keep);
        f.paths[i].key = 1;
        opxy::draw::place(f, fx::markers + i, (x + 3) * 1024, 112 * 1024, 1024, 0, opxy::draw::keep);
    }
}

static bool inside(const Frame& f) {
    const auto in = [](double x, double y) { return x >= 0 && x <= 480 && y >= 0 && y <= 222; };
    for (u32 i = 0; i < fx::node_total; ++i) if (!in(f.nodes[i].x / 1024., f.nodes[i].y / 1024.)) return false;
    for (u32 p = 0; p < fx::outlines; ++p) for (const auto& q : f.paths[p].points) {
        const double s = f.nodes[p].scale / 1024.;
        if (!in((f.nodes[p].x + q.x * s) / 1024., (f.nodes[p].y + q.y * s) / 1024.)) return false;
    }
    for (u32 i = fx::shadows; i < fx::shadows + 8; ++i)
        if (!in(f.nodes[i].x / 1024. - 50, 100) || !in(f.nodes[i].x / 1024. + 50, 100)) return false;
    for (const auto& t : f.texts) if (t.chars[0] && !in(t.x / 1024., t.y / 1024.)) return false;
    return true;
}

int main() {
    long frames = 0, bad = 0;
    fx::Layer layer;
    static Frame f{};
    unsigned long long now = 1;
    for (int run = 0; run < 600; ++run) {
        DeviceControls c;
        ProjectSettings p;
        p.mix.enabled = run % 9 != 0;
        auto& x = p.mix.controls;
        x.character = run % 3 ? Mix : run & 3;
        for (auto* v : {&x.depth, &x.time, &x.upward, &x.downward, &x.wide, &x.crossover, &x.low_protect, &x.calm})
            *v = rand() % 4 == 0 ? 0 : rand() % 3 == 0 ? q31::maximum : static_cast<i32>(rand());
        c.load(p);
        c.select_mix(true);
        for (int i = 0; i <= run % 3; ++i) c.module(2, false);
        for (int t = 0; t < 300; ++t) {
            Panel n{};
            c.panel(n);
            page(f, n);
            const i32 loud = t > 250 ? 0 : t % 8 ? (1 << (8 + run % 23)) / 5 : (1 << (8 + run % 23)) - 1;
            now += 16667 + (rand() & 4095);
            layer.draw(f, n, t < 20, now, loud, -loud / 2);
            ++frames;
            if (!opxy::draw::valid(f) || !inside(f)) ++bad;
        }
    }
    printf("%ld frames, %ld refused or off the screen\n%s\n", frames, bad, bad ? "FAILED" : "ALL OK");
    return bad != 0;
}
