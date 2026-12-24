#pragma once
#include "client/systems/model/ClassicVisuals.hpp"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

// The first person hand of Java 1.7, in the steps of ItemRenderer.renderItemInFirstPerson.
namespace perlin::hand::classic {
    inline glm::mat4 Move(float x, float y, float z) {
        return glm::translate(glm::mat4(1.0f), {x, y, z});
    }
    inline glm::mat4 Turn(float degrees, float x, float y, float z) {
        return glm::rotate(glm::mat4(1.0f), glm::radians(degrees), {x, y, z});
    }

    struct Held {
        float swing = 0, equip = 0, partial = 0;
        // For how many ticks the item is eaten or a bow is drawn, or 0.
        int eating = 0, drawing = 0;
        bool blocking = false;
    };

    // How far a drawn bow is pulled, from 0 to 1.
    inline float Pull(float used) {
        const float pull = used / 20.0f;
        return std::min((pull * pull + pull * 2.0f) / 3.0f, 1.0f);
    }

    // The place of the held item, for the right hand. The item's own model comes after it.
    inline glm::mat4 Item(const Held& held) {
        constexpr float pi = std::numbers::pi_v<float>;
        const bool inUse = held.eating > 0 || held.drawing > 0 || held.blocking;
        const float swung = std::sin(held.swing * pi), root = std::sin(std::sqrt(held.swing) * pi);
        glm::mat4 m(1.0f);
        if (held.eating > 0) {
            const auto pose = entity::classic::Eating(33.0f - static_cast<float>(held.eating) - held.partial);
            m = m * Move(0.0f, pose.bob, 0.0f) * Move(pose.ease * 0.6f, -pose.ease * 0.5f, 0.0f) * Turn(pose.ease * 90.0f, 0, 1, 0) * Turn(pose.ease * 10.0f, 1, 0, 0) * Turn(pose.ease * 30.0f, 0, 0, 1);
        }
        if (!inUse)
            m = m * Move(-root * 0.4f, std::sin(std::sqrt(held.swing) * pi * 2.0f) * 0.2f, -swung * 0.2f);
        m = m * Move(0.7f * 0.8f, -0.65f * 0.8f - held.equip * 0.6f, -0.9f * 0.8f) * Turn(45.0f, 0, 1, 0);
        m = m * Turn(-std::sin(held.swing * held.swing * pi) * 20.0f, 0, 1, 0) * Turn(-root * 20.0f, 0, 0, 1) * Turn(-root * 80.0f, 1, 0, 0);
        m = m * glm::scale(glm::mat4(1.0f), glm::vec3(0.4f));
        if (held.blocking) // ItemRenderer.doBlockTransformations
            m = m * Move(-0.5f, 0.2f, 0.0f) * Turn(30.0f, 0, 1, 0) * Turn(-80.0f, 1, 0, 0) * Turn(60.0f, 0, 1, 0);
        if (held.drawing > 0) {
            const float used = std::max(0.0f, static_cast<float>(held.drawing) - 1.0f + held.partial);
            const float pull = Pull(used);
            m = m * Turn(-18.0f, 0, 0, 1) * Turn(-12.0f, 0, 1, 0) * Turn(-8.0f, 1, 0, 0) * Move(-0.9f, 0.2f, 0.0f);
            if (pull > 0.1f)
                m = m * Move(0.0f, std::sin((used - 0.1f) * 1.3f) * 0.01f * (pull - 0.1f), 0.0f);
            m = m * Move(0.0f, 0.0f, pull * 0.1f) * Turn(-335.0f, 0, 0, 1) * Turn(-50.0f, 0, 1, 0) * Move(0.0f, 0.5f, 0.0f) * glm::scale(glm::mat4(1.0f), glm::vec3(1.0f, 1.0f, 1.0f + pull * 0.2f)) * Move(0.0f, -0.5f, 0.0f) * Turn(50.0f, 0, 1, 0) * Turn(335.0f, 0, 0, 1);
        }
        return m;
    }

    // From the item's place to its model: a block is a cube, and any other item is a flat sheet one sixteenth thick.
    inline glm::mat4 Model(bool block) {
        if (block)
            return Turn(90.0f, 0, 1, 0) * Move(-0.5f, -0.5f, -0.5f);
        return Move(0.0f, -0.3f, 0.0f) * glm::scale(glm::mat4(1.0f), glm::vec3(1.5f)) * Turn(50.0f, 0, 1, 0) * Turn(335.0f, 0, 0, 1) * Move(-0.9375f, -0.0625f, 0.0f) * Move(1.0f, 0.0f, 0.5f - 1.0f / 32.0f) * Turn(180.0f, 0, 1, 0);
    }

    // The place of the empty hand, up to the arm's own model. side is 1 for the right arm and -1 for the left.
    inline glm::mat4 Arm(float swing, float equip, float side, float unit = 1.0f) {
        constexpr float pi = std::numbers::pi_v<float>;
        const float root = std::sqrt(swing);
        glm::mat4 m = Move(side * (-0.3f * std::sin(root * pi) + 0.64000005f), 0.4f * std::sin(root * pi * 2.0f) - 0.6f - equip * 0.6f, -0.4f * std::sin(swing * pi) - 0.71999997f);
        m = m * Turn(side * 45.0f, 0, 1, 0) * Turn(side * std::sin(root * pi) * 70.0f, 0, 1, 0) * Turn(side * std::sin(swing * swing * pi) * -20.0f, 0, 0, 1);
        return m * Move(-side * unit, 3.6f * unit, 3.5f * unit) * Turn(side * 120.0f, 0, 0, 1) * Turn(200.0f, 1, 0, 0) * Turn(side * -135.0f, 0, 1, 0) * Move(side * 5.6f * unit, 0.0f, 0.0f);
    }
}
