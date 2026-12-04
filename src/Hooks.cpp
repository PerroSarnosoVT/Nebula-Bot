#include "State.hpp"
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/CCScheduler.hpp>
#include <Geode/ui/Notification.hpp>
using namespace geode::prelude;

// ---- Speed hack ----
class $modify(NBScheduler, CCScheduler) {
    void update(float dt) {
        auto& s = nb::S();
        CCScheduler::update(s.speedOn ? dt * s.speed : dt);
    }
};

// ---- Entradas: grabar real / bloquear manuales durante bot ----
class $modify(NBBase, GJBaseGameLayer) {
    void handleButton(bool down, int button, bool isPlayer1) {
        auto& s = nb::S();
        if (!s.injecting && s.armed) {
            if (s.mode == nb::Mode::Play || s.mode == nb::Mode::Train) return;
            if (s.mode == nb::Mode::Record && button == 1 && isPlayer1)
                s.rec.push_back({s.frame, down});
        }
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }
};

// ---- Sensores de la red neuronal ----
static std::array<float, nb::NI> sense(PlayLayer* pl) {
    auto p = pl->m_player1;
    float px = p->getPositionX(), py = p->getPositionY();
    float hd = 300, hy = 0, sd = 300, sy = 0;
    for (auto o : CCArrayExt<GameObject*>(pl->m_objects)) {
        auto t = o->m_objectType;
        bool haz = t == GameObjectType::Hazard, sol = t == GameObjectType::Solid;
        if (!haz && !sol) continue;
        float dx = o->getPositionX() - px;
        if (dx < -5.f || dx > 300.f) continue;
        float dy = o->getPositionY() - py;
        if (haz && dx < hd) { hd = dx; hy = dy; }
        if (sol && dx < sd) { sd = dx; sy = dy; }
    }
    return {hd / 300.f, hy / 60.f, sd / 300.f, sy / 60.f,
            float(p->m_yVelocity) / 15.f,
            p->m_isOnGround ? 1.f : 0.f,
            p->m_isUpsideDown ? 1.f : -1.f};
}

class $modify(NBPlayLayer, PlayLayer) {
    struct Fields {
        CCDrawNode* draw = nullptr;
        CCLabelBMFont* info = nullptr;
    };

    void resetLevel() {
        auto& s = nb::S();
        {
            std::string n;
            for (char c : std::string(m_level->m_levelName)) n += std::isalnum((unsigned char)c) ? c : '_';
            s.level = n;
        }
        if (s.mode == nb::Mode::Train && s.armed && s.frame > 0)
            s.evo.finish(s.lastX, s.rec);
        PlayLayer::resetLevel();
        s.frame = 0; s.idx = 0; s.lastX = 0.f; s.holding = false;
        s.rec.clear();
        s.armed = s.mode != nb::Mode::Idle;
    }

    void postUpdate(float dt) {
        auto& s = nb::S();
        if (s.armed && !m_player1->m_isDead) {
            s.injecting = true;
            if (s.mode == nb::Mode::Play) {
                while (s.idx < s.play.size() && s.play[s.idx].frame <= s.frame) {
                    this->handleButton(s.play[s.idx].down, 1, true);
                    s.idx++;
                }
            } else if (s.mode == nb::Mode::Train && !s.evo.pop.empty()) {
                bool want = s.evo.decide(sense(this));
                if (want != s.holding) {
                    this->handleButton(want, 1, true);
                    s.holding = want;
                    s.rec.push_back({s.frame, want});
                }
            }
            s.injecting = false;
        }
        PlayLayer::postUpdate(dt);
        s.frame++;
        if (!m_player1->m_isDead) s.lastX = m_player1->getPositionX();
        this->drawBoxes();
        this->drawInfo();
    }

    void drawBoxes() {
        auto& s = nb::S();
        if (!m_fields->draw) {
            m_fields->draw = CCDrawNode::create();
            m_objectLayer->addChild(m_fields->draw, 1000);
        }
        auto d = m_fields->draw;
        d->clear();
        if (!s.hitboxes) return;
        auto box = [&](CCRect r, ccColor4F c) {
            CCPoint v[4] = {{r.getMinX(), r.getMinY()}, {r.getMaxX(), r.getMinY()},
                            {r.getMaxX(), r.getMaxY()}, {r.getMinX(), r.getMaxY()}};
            d->drawPolygon(v, 4, {c.r, c.g, c.b, .15f}, .5f, c);
        };
        float px = m_player1->getPositionX();
        for (auto o : CCArrayExt<GameObject*>(m_objects)) {
            auto t = o->m_objectType;
            if (t != GameObjectType::Hazard && t != GameObjectType::Solid) continue;
            if (std::abs(o->getPositionX() - px) > 400.f) continue;
            box(o->getObjectRect(), t == GameObjectType::Hazard ? ccColor4F{1, 0, 0, 1} : ccColor4F{0, .4f, 1, 1});
        }
        box(m_player1->getObjectRect(), {0, 1, 0, 1});
        if (m_player2 && m_gameState.m_isDualMode) box(m_player2->getObjectRect(), {0, 1, 0, 1});
    }

    void drawInfo() {
        auto& s = nb::S();
        if (!m_fields->info) {
            auto l = CCLabelBMFont::create("", "chatFont.fnt");
            l->setAnchorPoint({0, 1}); l->setScale(.7f); l->setOpacity(170);
            l->setPosition(6, CCDirector::get()->getWinSize().height - 6);
            this->addChild(l, 200);
            m_fields->info = l;
        }
        auto l = m_fields->info;
        l->setVisible(s.info);
        if (!s.info) return;
        char const* m[] = {"Libre", "Grabando", "Reproduciendo", "IA"};
        std::string t = fmt::format("Frame {}  |  {}", s.frame, m[(int)s.mode]);
        if (s.mode == nb::Mode::Train)
            t += fmt::format("\nGen {}  #{}/{}  mejor X {:.0f}", s.evo.gen, s.evo.cur + 1, s.evo.pop.size(), s.evo.best.fit);
        l->setString(t.c_str());
    }

    void destroyPlayer(PlayerObject* p, GameObject* o) {
        auto& s = nb::S();
        if (s.noclip && s.mode != nb::Mode::Train && o != m_anticheatSpike) return;
        PlayLayer::destroyPlayer(p, o);
    }

    void levelComplete() {
        auto& s = nb::S();
        if (s.armed && s.mode == nb::Mode::Train) {
            s.evo.finish(1e9f, s.rec);
            std::string n;
            for (char c : std::string(m_level->m_levelName)) n += std::isalnum((unsigned char)c) ? c : '_';
            auto name = nb::uniqueName("IA_" + n);
            nb::save(name, s.evo.best.inputs);
            s.mode = nb::Mode::Idle; s.armed = false;
            Notification::create("IA completó el nivel. Macro guardada.", NotificationIcon::Success)->show();
        }
        PlayLayer::levelComplete();
    }
};
