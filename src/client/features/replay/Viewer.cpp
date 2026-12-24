#include "client/features/replay/Viewer.hpp"
#include "client/features/replay/Studio.hpp"
#include "client/screen/screens/inventory/InventoryView.hpp"
#include "client/systems/entity/EntityRenderer.hpp"
#include "client/systems/model/HudState.hpp"
#include "client/systems/model/Smoothing.hpp"
#include "client/systems/multiplayer/GameSession.hpp"
#include "client/systems/replay/ReplayTickClock.hpp"
#include "client/systems/sprites/ItemData.hpp"
#include "client/ui/HudFeed.hpp"
#include "network/java/JavaInventory.hpp"
#include "util/Json.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <memory>
#include <string_view>
#include <utility>

#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>

// clang-format off
EM_JS(int, perlin_js_viewer_frame, (double timeMs, double durationMs, int ready, int paused, int seeking, int known, double x, double y, double z, double stood, double* out), {
    var view = Module['viewerFrame'] ? Module['viewerFrame'](timeMs, durationMs, !!ready, !!paused, !!seeking, known ? [x, y, z] : null, stood) : null;
    if (!view) return 0;
    var i = out >>> 3;
    for (var n = 0; n < 10; ++n) HEAPF64[i + n] = view[n];
    return 1;
});
EM_JS(int, perlin_js_viewer_eyes, (double timeMs, double* out), {
    var eyes = Module['viewerEyes'] ? Module['viewerEyes'](timeMs) : null;
    if (!eyes) return 0;
    var i = out >>> 3;
    for (var n = 0; n < 6; ++n) HEAPF64[i + n] = eyes[n];
    return 1;
});
EM_JS(int, perlin_js_viewer_places, (double timeMs, double* out, int most), {
    var places = Module['viewerPlaces'] ? Module['viewerPlaces'](timeMs < 0 ? null : timeMs) : null;
    if (!places) return 0;
    var i = out >>> 3, count = Math.min(most, places.length);
    for (var n = 0; n < count; ++n) HEAPF64[i + n] = places[n];
    return count;
});
EM_JS(uint8_t*, perlin_js_viewer_sound, (const char* path, int* size), {
    try {
        // The browser gives plain bytes of a request that waits only to a thread other than the main one, but text to both.
        var request = new XMLHttpRequest();
        request.open('GET', '/api/perlin/sounds/' + UTF8ToString(path), false);
        request.overrideMimeType('text/plain; charset=x-user-defined');
        request.send();
        if (request.status !== 200) return 0;
        var text = request.responseText, data = _malloc(text.length + 1);
        for (var i = 0; i < text.length; ++i) HEAPU8[data + i] = text.charCodeAt(i) & 255;
        HEAP32[size >> 2] = text.length;
        return data;
    } catch (err) {
        return 0;
    }
});
// clang-format on
#endif

namespace perlin::replay {
    Viewer& TheViewer() {
        static Viewer viewer;
        return viewer;
    }

    bool AskPageForView(double timeMs, double durationMs, bool ready, bool paused, bool seeking, const entity::Entity* followed, double partialTick, double stood, Viewer::View& out) {
#ifdef __EMSCRIPTEN__
        double raw[10];
        const glm::dvec3 at = followed ? followed->InterpolatedPosition(partialTick) : glm::dvec3(0.0);
        if (!perlin_js_viewer_frame(timeMs, durationMs, ready, paused, seeking, followed != nullptr, at.x, at.y, at.z, stood, raw))
            return false;
        out = {raw[0], raw[1], raw[2], raw[3], raw[4], raw[5], raw[6], raw[7], raw[8], raw[9]};
        return true;
#else
        return false;
#endif
    }

    // Where the eyes of the watched player are at a moment of the replay, how they look, and how many ticks that player has used the held item, or -1. False when the page does not know it.
    static bool AskPageForEyes(double timeMs, glm::dvec3& eye, float& yaw, float& pitch, double& useTicks) {
#ifdef __EMSCRIPTEN__
        double raw[6];
        if (!perlin_js_viewer_eyes(timeMs, raw))
            return false;
        eye = {raw[0], raw[1], raw[2]};
        yaw = static_cast<float>(raw[3]);
        pitch = static_cast<float>(raw[4]);
        useTicks = raw[5];
        return true;
#else
        return false;
#endif
    }

    audio::SoundSystem::PackAssets PageSounds() {
        audio::SoundSystem::PackAssets assets;
        assets.layerCount = 1;
        assets.read = [](uint32_t, const std::string& path, std::vector<uint8_t>& bytes) {
#ifdef __EMSCRIPTEN__
            int size = 0;
            const std::unique_ptr<uint8_t, decltype(&std::free)> data(perlin_js_viewer_sound(path.c_str(), &size), &std::free);
            if (!data)
                return false;
            bytes.assign(data.get(), data.get() + size);
            return true;
#else
            return false;
#endif
        };
        return assets;
    }

    void Viewer::Follow(GameSession* session, bool jumped) {
        const auto wanted = static_cast<uint64_t>(view.watched);
        jumped |= std::exchange(gap, false);
        if (!wanted || !session || !session->Entities().Find(wanted, player)) {
            tiltEnds |= player.runtimeId != 0;
            player.runtimeId = 0;
            spawn = 0;
            unseen.clear();
            return;
        }
        std::erase_if(unseen, [&](const Moment& at) {
            return at.player.runtimeId != player.runtimeId || at.player.spawnSerial != player.spawnSerial;
        });
        if (jumped || spawn != player.spawnSerial) {
            const entity::Entity& first = unseen.empty() ? player : unseen.front().player;
            spawn = player.spawnSerial;
            swings = first.swingSerial;
            hurts = first.hurtSerial;
            hurt = moved = false;
            handIsOld = tiltEnds = true;
            bob = {};
        }
        if (std::exchange(fresh, false) && !unseen.empty()) {
            unseenTicks = static_cast<int>(unseen.size()) - 1;
            for (size_t i = 0; i < unseen.size(); ++i) {
                if (unseen[i].player.hurtSerial == hurts)
                    continue;
                hurts = unseen[i].player.hurtSerial;
                hurt = true;
                hurtTicks = unseenTicks - static_cast<int>(i);
            }
        }
        if (player.hurtSerial != hurts) {
            hurts = player.hurtSerial;
            hurt = true;
            hurtTicks = 0;
        }
    }

    void Viewer::PlayUnseen(GameSession& session, entity::EntityRenderer& renderer, bool bedrockAnimations, double timeMs) {
        if (timeMs - playedMs > 2.0 * ReplayTickClock::tickMs) {
            gap = particlesEnd = true;
            unseen.clear();
            unseenParticles.clear();
            // Those of the part that is left out.
            session.TakeParticles();
        }
        unseenParticles.push_back(session.TakeParticles());
        playedMs = timeMs;
        fresh = true;
        session.Entities().Snapshot(unseenEntities);
        renderer.ResolveSeats(unseenEntities, bedrockAnimations);
        Place(unseenEntities, timeMs);
        entity::EntityRenderer::FrameIn in;
        in.replay = true;
        in.time = timeMs / 1000.0;
        in.partialTick = 0.0f;
        in.bedrockAnimations = bedrockAnimations;
        in.bedrockOffhandParity = session.BedrockOffhandParity();
        renderer.AdvanceViews(unseenEntities, in);
        Moment at;
        if (view.watched > 0 && session.Entities().Find(static_cast<uint64_t>(view.watched), at.player) && AskPageForEyes(timeMs, at.eye, at.yaw, at.pitch, at.useTicks))
            unseen.push_back(std::move(at));
    }

    void Viewer::Hold(HandRenderer::TickIn& hand, const Moment& at) {
        const entity::Entity& player = at.player;
        const auto item = [](const std::string& name, int aux, const std::string& head, const CrossbowState& crossbow, bool enchanted, int64_t color) {
            ui::HudItem out;
            out.name = name;
            out.count = name.empty() ? 0 : 1;
            out.aux = aux;
            out.headTexture = head;
            out.maxDamage = ui::MaxDurability(name);
            out.crossbow = crossbow;
            out.enchanted = enchanted;
            out.Dye(color);
            return out;
        };
        const auto usable = [](const std::string& name) {
            static constexpr std::string_view kUsable[] = {"minecraft:bow", "minecraft:crossbow", "minecraft:trident", "minecraft:shield", "minecraft:spyglass", "minecraft:goat_horn", "minecraft:brush"};
            return ui::IsFood(name) || name.ends_with("_spear") || std::ranges::find(kUsable, name) != std::end(kUsable);
        };
        hand.yaw = at.yaw;
        hand.pitch = at.pitch;
        hand.main = item(player.mainHand, player.mainHandAux, player.mainHandHeadTexture, player.mainHandCrossbow, player.mainHandEnchanted, player.mainHandColor);
        hand.off = item(player.offHand, player.offHandAux, player.offHandHeadTexture, player.offHandCrossbow, player.offHandEnchanted, player.offHandColor);
        hand.slot = 0;
        hand.sneaking = player.Has(entity::flag::Sneaking);
        hand.survival = true;
        // A sword in use is a block. The recording can be of a Java player, which the replay plays as a Bedrock one.
        hand.swordsBlock = true;
        hand.useHeld = at.useTicks >= 0;
        hand.useOff = hand.useHeld && !usable(player.mainHand) && usable(player.offHand);
        hand.eating = hand.useHeld && ui::IsFood(hand.useOff ? player.offHand : player.mainHand);
        hand.consumeTicks = hand.eating ? static_cast<int>(at.useTicks) : -1;
    }

    void Viewer::Step(HandRenderer::TickIn& hand, HandRenderer& renderer, const HandSettings& settings, const Moment& at) {
        Hold(hand, at);
        if (at.player.swingSerial != swings) {
            if (at.player.swingOffhand.value_or(false))
                renderer.SwingOffhand();
            else
                renderer.Swing(settings);
        }
        swings = at.player.swingSerial;

        const glm::dvec3 step = moved ? at.eye - lastEye : glm::dvec3(0.0);
        const double distance = std::hypot(step.x, step.z);
        lastEye = at.eye;
        moved = true;
        // A longer step is a teleport.
        if (distance < 8.0)
            bob.Tick(distance, distance * 0.546, at.player.onGround, at.player.Has(entity::flag::Swimming), step.y, hand.sneaking);
    }

    void Viewer::Tick(HandRenderer::TickIn& hand, HandRenderer& renderer, const HandSettings& settings, const glm::dvec3& eye) {
        std::vector<Moment> moments = std::exchange(unseen, {});
        if (moments.empty())
            moments.push_back({player, eye, view.useTicks, hand.yaw, hand.pitch});
        if (std::exchange(handIsOld, false)) {
            // Long enough for a swing or a change of the item to end, and then the use that goes on now.
            Hold(hand, moments.front());
            HandRenderer::TickIn rest = hand;
            rest.useHeld = rest.useOff = rest.eating = false;
            rest.consumeTicks = -1;
            for (int i = 0; i < 12; ++i)
                renderer.Tick(rest, settings);
            for (int i = 1; i < std::min(moments.front().useTicks, 40.0); ++i)
                renderer.Tick(hand, settings);
        }
        for (size_t i = 0; i < moments.size(); ++i) {
            // The caller ticks the last one.
            if (i > 0)
                renderer.Tick(hand, settings);
            Step(hand, renderer, settings, moments[i]);
        }
    }

    void Viewer::Place(std::vector<entity::Entity>& entities, double timeMs) {
#ifdef __EMSCRIPTEN__
        // Each entity is its runtime id, x, y, z, yaw, head yaw, pitch, opacity, and 0 when its name is hidden. An opacity below 1 is a see-through copy of the entity, and leaves the entity itself where it is. A copy with 2 in the last place is orange.
        constexpr size_t kFields = 9;
        places.resize(kFields * 256);
        const auto count = static_cast<size_t>(perlin_js_viewer_places(timeMs, places.data(), static_cast<int>(places.size())));
        std::vector<entity::Entity> copies;
        for (size_t i = 0; i + kFields <= count; i += kFields) {
            const double* p = &places[i];
            const auto it = std::ranges::find(entities, static_cast<uint64_t>(p[0]), &entity::Entity::runtimeId);
            if (it == entities.end())
                continue;
            entity::Entity* e = &*it;
            if (p[7] < 1.0) {
                e = &copies.emplace_back(*it);
                // The renderer keeps the steps and the pose of each entity by its id.
                e->runtimeId |= entity::EntityRenderer::kCopyId;
                e->opacity = static_cast<float>(p[7]);
                if (p[8] == 2)
                    e->copyColor = {1.0f, 0.62f, 0.3f};
            }
            e->pos = e->prevPos = {p[1], p[2], p[3]};
            e->yaw = e->prevYaw = static_cast<float>(p[4]);
            e->headYaw = e->prevHeadYaw = static_cast<float>(p[5]);
            e->pitch = e->prevPitch = static_cast<float>(p[6]);
            if (p[8] == 0) {
                e->nameTagKnown = true;
                e->nameTag.clear();
            }
        }
        // The copies come last, because they are blended with what was drawn before them.
        std::ranges::move(copies, std::back_inserter(entities));
#endif
    }

    static ui::HudItem Shown(const Viewer::Hud::Item& from) {
        ui::HudItem to;
        to.name = from.name;
        to.count = from.count;
        to.enchanted = from.enchanted;
        to.Dye(from.colour);
        to.maxDamage = ui::MaxDurability(from.name);
        to.aux = to.maxDamage > 0 ? std::clamp(from.damage, 0, to.maxDamage) : from.kind;
        return to;
    }

    void Viewer::FillHud(ui::HudState& state) const {
        if (!hud)
            return;
        state.mode = ui::GameModeFromProtocol(hud->mode);
        state.health = hud->health;
        state.maxHealth = std::max(1.0f, hud->maxHealth);
        state.absorption = hud->absorption;
        state.food = hud->food;
        state.xpLevel = hud->level;
        state.xpProgress = hud->progress;
        state.air = hud->air;
        state.poison = hud->poison;
        state.wither = hud->wither;
        state.regeneration = hud->regeneration;
        state.hungerEffect = hud->hunger;
        state.selectedSlot = std::clamp(hud->selected, 0, 8);
        for (size_t i = 0; i < std::size(state.hotbar); ++i)
            state.hotbar[i] = i < hud->hotbar.size() ? Shown(hud->hotbar[i]) : ui::HudItem{};
        state.offhand = Shown(hud->offhand);
        state.armor = 0;
        for (const Hud::Item& piece : hud->armour)
            state.armor += ui::ArmorPoints(piece.name);
        state.armor = std::min(20, state.armor);
    }

    void Viewer::FillScreen(ui::InventoryView& view) const {
        const Hud::Screen& screen = *hud->screen;
        const std::string_view kind = screen.kind;
        const auto fill = [](auto& to, const std::vector<Hud::Item>& from, size_t first = 0) {
            for (size_t i = 0; i < to.size() && first + i < from.size(); ++i)
                to[i] = Shown(from[first + i]);
        };
        view.title = screen.title;
        view.cursor = Shown(screen.cursor);
        view.hoveredId = screen.over;
        fill(view.slots, screen.carried);
        if (kind == "inventory") {
            for (size_t i = 0; i < view.armor.size() && i < hud->armour.size(); ++i)
                view.armor[i] = Shown(hud->armour[i]);
            view.offhand = Shown(hud->offhand);
            fill(view.craft, screen.grid);
            view.title.clear();
            return;
        }
        if (kind == "crafting") {
            view.workbench = true;
            fill(view.work, screen.slots, 1);
            if (!screen.slots.empty())
                view.output = Shown(screen.slots.front());
            return;
        }
        static constexpr std::pair<std::string_view, int> kFurnaces[] = {{"furnace", 0}, {"blast_furnace", 1}, {"smoker", 2}};
        static constexpr std::pair<std::string_view, int> kLayouts[] = {{"hopper", ui::kJavaHopper}, {"generic_3x3", ui::kJavaDispenser}, {"crafter_3x3", ui::kJavaDispenser}, {"brewing_stand", ui::kJavaBrewing}, {"enchantment", ui::kJavaEnchanting}, {"anvil", ui::kJavaAnvil}, {"beacon", ui::kJavaBeacon}, {"merchant", ui::kJavaVillager}};
        view.chestItems.resize(std::max(view.chestItems.size(), screen.slots.size()));
        fill(view.chestItems, screen.slots);
        if (const auto* furnace = std::ranges::find(kFurnaces, kind, &std::pair<std::string_view, int>::first); furnace != std::end(kFurnaces)) {
            view.furnace = furnace->second;
            view.chestRows = -1;
        } else if (const auto* layout = std::ranges::find(kLayouts, kind, &std::pair<std::string_view, int>::first); layout != std::end(kLayouts)) {
            view.javaKind = layout->second;
            // Else a brewing stand has no slot for its fuel.
            view.java1122 = true;
        } else if (const auto* menu = java::WorkstationFor("minecraft:" + screen.kind); menu && menu->kind != java::WindowKind::Lectern) {
            view.javaKind = static_cast<int>(menu->kind);
        } else {
            view.chestSlotCount = static_cast<int>(screen.slots.size());
            view.chestRows = std::clamp((view.chestSlotCount + 8) / 9, 1, 6);
        }
    }

    void Studio::SetViewerOption(std::string_view name, double value) {
        const bool on = value != 0;
        if (name == "viewBobbing")
            options.hand.viewBobbing = on;
        else if (name == "bedrockAnimations")
            options.bedrockAnimations = on;
        else if (name == "bedrockLook")
            options.renderingStyle = on ? "bedrock" : "java";
        else if (name == "nametags")
            TheViewer().nametags = on;
        else if (name == "hitboxes")
            TheViewer().hitboxes = on;
        else if (name == "swingInUse")
            TheViewer().swingInUse = on;
        else if (name == "hand")
            options.hand.show = on;
        else if (name == "damageTilt")
            options.damageTilt = static_cast<int>(value);
        else if (name == "renderDistance")
            options.renderDistance = static_cast<int>(value);
        else if (name == "clouds")
            options.clouds = on;
        else if (name == "volume") {
            options.sound.master = static_cast<float>(value);
            options.sound.music = 0.0f;
        }
        else if (name == "maxFps")
            options.maxFps = static_cast<int>(value);
    }

    bool Viewer::TakeHurt() {
        return std::exchange(hurt, false);
    }

    bool Viewer::TakeParticleEnd() {
        return std::exchange(particlesEnd, false);
    }

    std::vector<std::vector<session::ParticleEvent>> Viewer::TakeUnseenParticles() {
        return std::exchange(unseenParticles, {});
    }

    bool Viewer::TakeTiltEnd() {
        return std::exchange(tiltEnds, false);
    }

    namespace {
        void Submit(abi::ReplayActionData request) {
            if (Studio* studio = TheViewer().studio)
                studio->SubmitAutomation(request);
        }
    }
}

#ifdef __EMSCRIPTEN__
using perlin::abi::ReplayAction;

extern "C" {
EMSCRIPTEN_KEEPALIVE void perlin_viewer_open(const char* path) {
    perlin::abi::ReplayActionData request;
    request.action = ReplayAction::Close;
    perlin::replay::Submit(request);
    request.action = ReplayAction::Open;
    request.path = path;
    perlin::replay::Submit(request);
}

EMSCRIPTEN_KEEPALIVE void perlin_viewer_seek(double timeMs) {
    perlin::abi::ReplayActionData request;
    request.action = ReplayAction::Seek;
    request.timeMs = timeMs;
    perlin::replay::Submit(request);
}

EMSCRIPTEN_KEEPALIVE void perlin_viewer_play(int playing, double speed) {
    perlin::abi::ReplayActionData request;
    request.action = ReplayAction::Transport;
    request.paused = !playing;
    request.speed = speed;
    perlin::replay::Submit(request);
}

// The fields of Viewer::Hud as JSON, or null for none.
EMSCRIPTEN_KEEPALIVE void perlin_viewer_hud(const char* json) {
    perlin::replay::TheViewer().hud = perlin::json::Read<perlin::replay::Viewer::Hud>(json);
    ++perlin::replay::TheViewer().huds;
}

// Four numbers for each block that someone breaks: x, y, z, and how far it is from 0 to 9.
EMSCRIPTEN_KEEPALIVE void perlin_viewer_cracks(const int* numbers, int count) {
    auto& cracks = perlin::replay::TheViewer().cracks;
    cracks.clear();
    for (int i = 0; i + 3 < count; i += 4)
        cracks.push_back({numbers[i], numbers[i + 1], numbers[i + 2], numbers[i + 3]});
}

EMSCRIPTEN_KEEPALIVE void perlin_viewer_set(const char* name, double value) {
    const std::string_view key = name;
    if (key == "smoothingTicks")
        perlin::entity::smoothingTicks = static_cast<int>(value);
    else if (auto* studio = perlin::replay::TheViewer().studio)
        studio->SetViewerOption(key, value);
}
}
#endif
