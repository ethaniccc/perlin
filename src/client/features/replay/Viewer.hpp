#pragma once
#include "client/systems/audio/SoundSystem.hpp"
#include "client/systems/hand/HandRenderer.hpp"
#include "client/systems/model/EntityTracker.hpp"
#include "client/systems/multiplayer/session/Views.hpp"

#include <cstdint>
#include <glm/glm.hpp>
#include <optional>
#include <string>
#include <vector>

namespace perlin {
    class GameSession;
}

namespace perlin::entity {
    class EntityRenderer;
}

namespace perlin::ui {
    struct HudState;
    struct InventoryView;
}

namespace perlin::replay {
    class Studio;

    // Perlin as a replay player inside another web page. That page has all the controls: it says which replay plays, where the camera is, and which player it looks through the eyes of.
    struct Viewer {
        bool on = false;
        Studio* studio = nullptr;

        // The camera of this frame, from the page. The angles are the ones of the game protocol.
        struct View {
            double x = 0, y = 0, z = 0, yaw = 0, pitch = 0, fov = 70;
            // The runtime id of the player whose eyes the camera is in, or 0.
            double watched = 0;
            // How many ticks that player has used the held item, or -1.
            double useTicks = -1;
            // The runtime id of the player that the page wants to know the place of, or 0.
            double followed = 0;
            // How many blocks behind this place the camera stands, when no block is in the way.
            double behind = 0;
        } view;
        // How far behind it stood in the last frame.
        double stood = 0;
        double frameSeconds = 0;
        // How much of the replay before the moment of a jump is played without drawing it. That is long enough for the poses there to be the same as after playing from the start.
        static constexpr double kUnseenMs = 2000.0;
        // The moment of the replay up to which the poses are.
        double playedMs = -1e9;
        bool seeking = false;
        // For the tilt of the camera after a hit: the ticks that a jump played, and those since the last hit in them.
        int unseenTicks = 0, hurtTicks = 0;
        bool nametags = true, hitboxes = false, swingInUse = false;

        // What the game shows a player of their own state: the hearts, the hunger, the hotbar and so on. Items have their Bedrock names, and colour is -1 for an item without one of its own.
        struct Hud {
            struct Item {
                std::string name;
                int count = 0, kind = 0, damage = 0;
                bool enchanted = false;
                int64_t colour = -1;
            };
            int mode = 0, food = 20, level = 0, air = 300, selected = 0;
            float health = 20, maxHealth = 20, absorption = 0, progress = 0;
            bool poison = false, wither = false, regeneration = false, hunger = false;
            std::vector<Item> hotbar, armour;
            Item offhand;

            // The screen with slots that the player has open.
            struct Screen {
                // The key of the menu without its namespace, such as generic_9x3, or inventory for the player's own.
                std::string kind, title;
                // What is in the container, what the player carries from the hotbar on, and the grid of the player's own screen.
                std::vector<Item> slots, carried, grid;
                Item cursor;
                // The slot under the mouse, as InventoryAddrFromId names it, or empty.
                std::string over;
            };
            std::optional<Screen> screen;
        };
        // The one that is on the screen, or none.
        std::optional<Hud> hud;
        // Counts the times that the page gave another one.
        int huds = 0;
        void FillHud(ui::HudState& state) const;
        // The screen that the player has open.
        void FillScreen(ui::InventoryView& view) const;
        // The watched player while their own inventory is open, or null.
        const entity::Entity* InOwnInventory() const {
            return Watching() && hud && hud->screen && hud->screen->kind == "inventory" ? &player : nullptr;
        }

        // The blocks that someone breaks, with how far they are from 0 to 9.
        std::vector<session::BlockCrack> cracks;

        entity::Entity player;
        WalkBob bob;

        bool Watching() const {
            return on && player.runtimeId != 0;
        }
        // jumped is true when the replay went on from another moment.
        void Follow(GameSession* session, bool jumped);
        // Plays one tick before the moment of a jump without drawing it.
        void PlayUnseen(GameSession& session, entity::EntityRenderer& renderer, bool bedrockAnimations, double timeMs);
        // True until the hand has the item and the pose of the player whose eyes the camera is in now.
        bool HandIsOld() const {
            return !seeking && (handIsOld || !unseen.empty());
        }
        void Tick(HandRenderer::TickIn& hand, HandRenderer& renderer, const HandSettings& settings, const glm::dvec3& eye);
        bool TakeHurt();
        // True once after the camera went to other eyes or the replay jumped, which end the tilt of an earlier hit.
        bool TakeTiltEnd();
        // True once after a jump that left out a part of the replay, which ends the particles from before it.
        bool TakeParticleEnd();
        // The particles that started in each tick that a jump played.
        std::vector<std::vector<session::ParticleEvent>> TakeUnseenParticles();
        // Moves entities to the places that the page gives for a moment, or for the frame, which are not smoothed again.
        void Place(std::vector<entity::Entity>& entities, double timeMs = -1);

    private:
        // The player whose eyes the camera is in at one tick.
        struct Moment {
            entity::Entity player;
            glm::dvec3 eye{0.0};
            double useTicks = -1;
            float yaw = 0, pitch = 0;
        };
        static void Hold(HandRenderer::TickIn& hand, const Moment& at);
        void Step(HandRenderer::TickIn& hand, HandRenderer& renderer, const HandSettings& settings, const Moment& at);
        std::vector<Moment> unseen;
        std::vector<entity::Entity> unseenEntities;
        std::vector<std::vector<session::ParticleEvent>> unseenParticles;
        uint64_t spawn = 0;
        uint32_t swings = 0, hurts = 0;
        bool hurt = false, moved = false, handIsOld = false, tiltEnds = false;
        // A jump left out a part of the replay, and there are ticks in unseen that Follow has not read.
        bool gap = false, fresh = false, particlesEnd = false;
        glm::dvec3 lastEye{0.0};
        std::vector<double> places;
    };

    Viewer& TheViewer();
    // The sounds of the game, which the page gives one by one when they are heard for the first time.
    audio::SoundSystem::PackAssets PageSounds();
    // Asks the page for the camera. False when the page gives none.
    bool AskPageForView(double timeMs, double durationMs, bool ready, bool paused, bool seeking, const entity::Entity* followed, double partialTick, double stood, Viewer::View& out);
}
