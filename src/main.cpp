#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/CCParticleSystemQuad.hpp>
#include <Geode/modify/CCMotionStreak.hpp>
#include <Geode/modify/CCCircleWave.hpp>
#include <Geode/modify/EffectGameObject.hpp>
#include <Geode/binding/ShaderGameObject.hpp>
#include <chrono>
#include "FpsMonitor.hpp"

using namespace geode::prelude;
using Clock = std::chrono::steady_clock;

// Physics safety: this mod only changes visual object flags, rendering (draw)
// and camera shake. It never hooks physics, collision or player update code.

// Switches read by the draw hooks. Loaded per level, Auto Boost can turn them on.
static bool s_hideParticles = false;
static bool s_hideTrails = false;
static bool s_hideWaves = false;
static bool s_noShake = false;
static bool s_noShaders = false; // set only at level start, so an effect can never get stuck
static Ref<GJGameLevel> s_forcedLdmLevel = nullptr;

// Puts the player's own Low Detail choice back once the level objects exist.
static void restoreLdm() {
    if (s_forcedLdmLevel) {
        s_forcedLdmLevel->m_lowDetailModeToggled = false;
        s_forcedLdmLevel = nullptr;
    }
}

class $modify(FriendlyPlayLayer, PlayLayer) {
    struct Fields {
        CCLabelBMFont* label = nullptr;
        FpsMonitor monitor;
        Clock::time_point last{};
        bool settingsLoaded = false;
        bool hideGlow = false;
        bool hideParticles = false;
        bool reduceEffects = false;
        int objects = 0;
        bool hideDecoration = false;
        int hiddenDecorations = 0;
    };

    bool init(GJGameLevel* level, bool dontCreateObjects) {
        restoreLdm();
        auto mod = Mod::get();
        s_noShaders = mod->getSettingValue<bool>("disable-shaders");

        // RobTop's own Low Detail Mode, only for levels whose creator added it.
        if (level && level->m_lowDetailMode && !level->m_lowDetailModeToggled &&
            mod->getSettingValue<bool>("auto-ldm")) {
            level->m_lowDetailModeToggled = true;
            s_forcedLdmLevel = level;
            log::info("Auto LDM: Low Detail Mode enabled for this level");
        }

        if (!PlayLayer::init(level, dontCreateObjects)) {
            restoreLdm();
            return false;
        }
        log::info("Shader effects disabled: {}", bool(s_noShaders));
        return true;
    }

    // Runs for every object while the level loads. These are the same switches
    // as the editor options No Glow, No Particle and No Effects.
    void addObject(GameObject* object) {
        auto f = m_fields.self();
        if (!f->settingsLoaded) {
            auto mod = Mod::get();
            f->hideGlow = mod->getSettingValue<bool>("hide-glow");
            f->hideParticles = mod->getSettingValue<bool>("hide-particles");
            f->reduceEffects = mod->getSettingValue<bool>("reduce-effects");
            f->hideDecoration = mod->getSettingValue<bool>("hide-decoration");
            f->settingsLoaded = true;
        }
        if (object) {
            if (f->hideGlow) object->m_hasNoGlow = true;
            if (f->hideParticles) object->m_hasNoParticles = true;
            if (f->reduceEffects) object->m_hasNoEffects = true;
            // Layout Mode: the editor's Hide switch, only for decoration type objects
            // (no hitbox). They stay in the level, so groups and triggers still work.
            if (f->hideDecoration && object->m_objectType == GameObjectType::Decoration) {
                object->m_isHide = true;
                f->hiddenDecorations++;
            }
            f->objects++;
        }
        PlayLayer::addObject(object);
    }

    void setupHasCompleted() {
        PlayLayer::setupHasCompleted();
        restoreLdm();

        auto mod = Mod::get();
        auto f = m_fields.self();
        s_hideParticles = mod->getSettingValue<bool>("hide-particles");
        s_hideTrails = mod->getSettingValue<bool>("hide-trails");
        s_hideWaves = mod->getSettingValue<bool>("reduce-effects");
        s_noShake = mod->getSettingValue<bool>("no-shake");
        bool autoBoost = mod->getSettingValue<bool>("auto-boost");
        int threshold = static_cast<int>(mod->getSettingValue<int64_t>("fps-threshold"));
        f->monitor.configure(autoBoost, threshold);

        if (mod->getSettingValue<bool>("show-fps")) {
            auto size = CCDirector::get()->getWinSize();
            f->label = CCLabelBMFont::create("FPS: --", "bigFont.fnt");
            f->label->setAnchorPoint({0.f, 1.f});
            f->label->setPosition({5.f, size.height - 5.f});
            f->label->setScale(0.35f);
            f->label->setOpacity(170);
            this->addChild(f->label, 1000);
        }

        log::info("Level loaded: {} objects processed", f->objects);
        log::info("Layout Mode: {} decoration objects hidden", f->hiddenDecorations);
        log::info("Settings: glowHidden={}, particlesHidden={}, reducedEffects={}",
            f->hideGlow, f->hideParticles, f->reduceEffects);
        log::info("Settings: trailsHidden={}, noShake={}, autoBoost={}, threshold={}",
            bool(s_hideTrails), bool(s_noShake), autoBoost, threshold);
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);

        auto f = m_fields.self();
        auto now = Clock::now();
        if (f->last != Clock::time_point{}) {
            auto sample = f->monitor.addFrame(std::chrono::duration<double>(now - f->last).count());
            if (sample.triggerBoost) {
                s_hideParticles = s_hideTrails = s_hideWaves = s_noShake = true;
                log::info("Auto Boost ON: FPS stayed low, last sample {:.1f}", sample.fps);
            }
            if (sample.ready) {
                if (f->label) {
                    auto text = fmt::format("FPS: {:.0f}{}", sample.fps, f->monitor.boosted() ? " BOOST" : "");
                    f->label->setString(text.c_str());
                }
                log::debug("FPS sample: {:.1f}", sample.fps);
            }
        }
        f->last = now;
    }

    void onQuit() {
        auto f = m_fields.self();
        log::info("Level closed: average FPS {:.1f}, autoBoostUsed={}",
            f->monitor.averageFps(), f->monitor.boosted());
        restoreLdm();
        PlayLayer::onQuit();
    }
};

class $modify(GJBaseGameLayer) {
    void shakeCamera(float duration, float strength, float interval) {
        if (s_noShake && PlayLayer::get()) return;
        GJBaseGameLayer::shakeCamera(duration, strength, interval);
    }
};

// Shader triggers only change how the screen looks.
class $modify(EffectGameObject) {
    void triggerObject(GJBaseGameLayer* layer, int uniqueID, std::vector<int> const* remapKeys) {
        if (s_noShaders && PlayLayer::get() &&
            typeinfo_cast<ShaderGameObject*>(static_cast<EffectGameObject*>(this))) {
            return;
        }
        EffectGameObject::triggerObject(layer, uniqueID, remapKeys);
    }
};

// The draw hooks only skip rendering. The objects still update and clean up.
class $modify(CCParticleSystemQuad) {
    void draw() {
        if (s_hideParticles && PlayLayer::get()) return;
        CCParticleSystemQuad::draw();
    }
};

class $modify(CCMotionStreak) {
    void draw() {
        if (s_hideTrails && PlayLayer::get()) return;
        CCMotionStreak::draw();
    }
};

class $modify(CCCircleWave) {
    void draw() {
        if (s_hideWaves && PlayLayer::get()) return;
        CCCircleWave::draw();
    }
};

$on_mod(Loaded) {
    log::info("GD Friendly loaded (by HoangPhuccGD)");
}
