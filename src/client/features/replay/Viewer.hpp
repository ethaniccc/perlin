#pragma once
#include "client/systems/audio/SoundSystem.hpp"
#include "client/systems/hand/HandRenderer.hpp"
#include "client/systems/model/EntityTracker.hpp"
#include "client/systems/multiplayer/session/Views.hpp"

#include <cstdint>
#include <deque>
#include <glm/glm.hpp>
#include <optional>
#include <string>
#include <unordered_map>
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
        // How much of the replay before the moment of a jump the particles and the hand are made from. The poses of entities come from the whole replay.
        static constexpr double kUnseenMs = 2000.0;
        // The moment of the replay up to which it has been drawn or its particles are.
        double playedMs = -1e9;
        bool seeking = false;
        // The ticks of the replay since a hit on the watched player, for the tilt of the camera, or -1.
        int sinceHurt = -1;
        // How far the replay is from its last tick to the next one, from 0 to 1.
        float partial = 0;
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
        // One tick of the replay, drawn or not. jumpTo is the moment that a jump goes to, or a very late one.
        void PlayTick(GameSession& session, entity::EntityRenderer& renderer, bool bedrockAnimations, double timeMs, double jumpTo);
        // The ticks that were played since the last call, without those of a jump.
        int TakeTicks();
        // True until the hand has the item and the pose of the player whose eyes the camera is in now.
        bool HandIsOld() const;
        // Ticks the hand for each tick of the replay that it has not had.
        void Tick(HandRenderer::TickIn& hand, HandRenderer& renderer, const HandSettings& settings);
        // True once after a jump that left out a part of the replay, which ends the particles from before it.
        bool TakeParticleEnd();
        // The particles that started in each tick that a jump played.
        std::vector<std::vector<session::ParticleEvent>> TakeUnseenParticles();
        // Moves entities to the places that the page gives for a moment, or for the frame, which are not smoothed again.
        void Place(std::vector<entity::Entity>& entities, double timeMs = -1);

    private:
        // A player at one tick.
        struct Past {
            double ms = 0;
            entity::Entity player;
        };
        // What the hand and the camera need of a player, from the whole replay.
        struct Seen {
            WalkBob bob;
            glm::dvec3 at{0.0};
            bool moved = false;
            std::deque<Past> past;
        };
        // What the page knows of the watched player at one tick.
        struct Eyes {
            float yaw = 0, pitch = 0;
            double useTicks = -1;
            int slot = 0;
            // Counts the right clicks that lower the hand, and the changes of the held stack that the player's own client did not make.
            int resets = 0, renewed = 0;
        };
        static bool AskPageForEyes(double timeMs, Eyes& out);
        static void Hold(HandRenderer::TickIn& hand, const entity::Entity& player, const Eyes& eyes);
        std::unordered_map<uint64_t, Seen> seen;
        std::vector<entity::Entity> tickEntities;
        std::vector<std::vector<session::ParticleEvent>> unseenParticles;
        // The player and spawn that the hand is of, and the last tick that it has had.
        uint64_t followed = 0, spawn = 0;
        double tickMs = -1, handMs = -1;
        int ticks = 0, resets = 0;
        bool handIsOld = false, particlesEnd = false;
        std::vector<double> places;
    };

    Viewer& TheViewer();
    // The sounds of the game, which the page gives one by one when they are heard for the first time.
    audio::SoundSystem::PackAssets PageSounds();
    // Asks the page for the camera. False when the page gives none.
    bool AskPageForView(double timeMs, double durationMs, bool ready, bool paused, bool seeking, const entity::Entity* followed, double partialTick, double stood, Viewer::View& out);
}
