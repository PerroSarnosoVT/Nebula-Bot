#pragma once
#include <Geode/Geode.hpp>
#include <array>
#include <random>
#include <algorithm>
#include <sstream>

namespace nb {
struct Input { int frame; bool down; };
using Inputs = std::vector<Input>;

// ---------- Neuroevolución: red 7 -> 8 -> 1 ----------
constexpr int NI = 7, NH = 8, NW = NI * NH + NH + NH + 1;
struct Genome { std::vector<float> w; float fit = 0.f; Inputs inputs; };

struct Evo {
    std::vector<Genome> pop;
    Genome best;
    int cur = 0, gen = 1;
    std::mt19937 rng{std::random_device{}()};

    float rnd(float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); }
    void randomize(Genome& g) { g.w.resize(NW); for (auto& x : g.w) x = rnd(-1.f, 1.f); }

    void init(int n = 30) {
        pop.assign(n, Genome{});
        for (auto& g : pop) randomize(g);
        best = Genome{}; cur = 0; gen = 1;
    }
    bool decide(std::array<float, NI> const& in) {
        auto const& w = pop[cur].w;
        float out = w[NW - 1];
        for (int j = 0; j < NH; j++) {
            float s = w[NH * NI + j];
            for (int i = 0; i < NI; i++) s += w[j * NI + i] * in[i];
            out += std::tanh(s) * w[NH * NI + NH + j];
        }
        return out > 0.f;
    }
    void finish(float x, Inputs in) {
        if (pop.empty()) return;
        auto& g = pop[cur];
        g.fit = x; g.inputs = std::move(in);
        if (g.fit > best.fit) best = g;
        if (++cur >= (int)pop.size()) next();
    }
    void next() {
        std::sort(pop.begin(), pop.end(), [](auto& a, auto& b) { return a.fit > b.fit; });
        size_t n = pop.size(), half = std::max<size_t>(2, n / 2);
        auto pick = [&]() -> Genome& {
            return pop[std::min(rng() % half, rng() % half)];
        };
        std::vector<Genome> np;
        for (int i = 0; i < 3; i++) { Genome g; g.w = pop[i].w; np.push_back(g); }
        while (np.size() < n) {
            Genome c;
            if (np.size() >= n - 3) randomize(c);
            else {
                auto& A = pick(); auto& B = pick();
                c.w.resize(NW);
                for (int k = 0; k < NW; k++) {
                    c.w[k] = rnd(0, 1) < .5f ? A.w[k] : B.w[k];
                    if (rnd(0, 1) < .12f) c.w[k] += std::normal_distribution<float>(0.f, .4f)(rng);
                }
            }
            np.push_back(std::move(c));
        }
        pop = std::move(np); cur = 0; gen++;
    }
};

// ---------- Estado global ----------
enum class Mode { Idle, Record, Play, Train };

struct State {
    Mode mode = Mode::Idle;
    bool armed = false, holding = false, injecting = false;
    bool noclip, hitboxes, speedOn, info;
    float speed;
    int frame = 0; float lastX = 0.f;
    size_t idx = 0;
    std::string level;
    Inputs rec, play;
    Evo evo;
    State() {
        auto m = geode::Mod::get();
        noclip = m->getSavedValue<bool>("noclip", false);
        hitboxes = m->getSavedValue<bool>("hitboxes", false);
        speedOn = m->getSavedValue<bool>("speedOn", false);
        info = m->getSavedValue<bool>("info", true);
        speed = m->getSavedValue<float>("speed", 1.f);
    }
};
inline State& S() { static State s; return s; }

// ---------- Macros guardadas (en los saved values del mod, sin tocar el sistema de archivos) ----------
inline std::vector<std::string> list() {
    return geode::Mod::get()->getSavedValue<std::vector<std::string>>("macro-list", {});
}
inline void save(std::string const& name, Inputs const& in) {
    auto m = geode::Mod::get();
    std::string d;
    for (auto& i : in) d += fmt::format("{} {} ", i.frame, i.down ? 1 : 0);
    m->setSavedValue("macro-data-" + name, d);
    auto l = list();
    if (std::find(l.begin(), l.end(), name) == l.end()) { l.push_back(name); m->setSavedValue("macro-list", l); }
}
inline std::string uniqueName(std::string const& base) {
    auto l = list();
    for (int n = 1;; n++) {
        auto s = fmt::format("{}_{}", base, n);
        if (std::find(l.begin(), l.end(), s) == l.end()) return s;
    }
}
inline bool load(std::string const& name, Inputs& out) {
    auto d = geode::Mod::get()->getSavedValue<std::string>("macro-data-" + name, "");
    if (d.empty()) return false;
    std::istringstream f(d);
    out.clear(); int fr, dn;
    while (f >> fr >> dn) out.push_back({fr, dn != 0});
    return true;
}
inline void remove(std::string const& name) {
    auto m = geode::Mod::get();
    auto l = list();
    l.erase(std::remove(l.begin(), l.end(), name), l.end());
    m->setSavedValue("macro-list", l);
    m->setSavedValue("macro-data-" + name, std::string());
}
}
