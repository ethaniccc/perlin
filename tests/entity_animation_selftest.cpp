#include "client/systems/entity/JavaAnimation.hpp"
#include "client/systems/model/Emote.hpp"
#include "client/systems/hand/ClassicPose.hpp"
#include "client/systems/hand/HandAnim.hpp"
#include "client/systems/hand/JumpTilt.hpp"
#include "util/Angles.hpp"
#include <glm/gtc/matrix_transform.hpp>
#include <iostream>
#include <array>
#include <fstream>
#include <sstream>
#include <cstdio>
#include <string>
using namespace perlin;
using namespace perlin::entity::java;
int failures = 0;
#define CHECK(x)                                                                                             \
    do {                                                                                                     \
        if (!(x)) {                                                                                          \
            std::cerr << __LINE__ << ": " #x "\n";                                                           \
            ++failures;                                                                                      \
        }                                                                                                    \
    } while (0)
bool Near(float a, float b, float epsilon = 0.0001f) {
    return std::abs(a - b) < epsilon;
}
struct Trace {
    float body, speed, phase;
    int ticks;
};
Trace Run(int fps) {
    BodyRotation body;
    body.Reset(0);
    WalkAnimation walk;
    double remainder = 0, previousTick = 0;
    int ticks = 0;
    for (int frame = 1; frame <= fps * 6; ++frame) {
        const double dt = 1.0 / fps, end = double(frame) / fps;
        remainder += dt;
        while (remainder + 1e-10 >= 0.05) {
            remainder = std::max(0.0, remainder - 0.05);
            const double t = end - remainder;
            const auto position = [](double time) {
                return std::min(time, 2.0) * 2.0 - std::max(time - 4.0, 0.0) * 2.0;
            };
            const double dx = position(t) - position(previousTick);
            body.PlayerTick(dx, 0, 179.0f + float(t) * 2, t > 3 && t < 3.5);
            walk.Tick(float(std::abs(dx)), false);
            previousTick = t;
            ++ticks;
        }
    }
    const float p = float(remainder / 0.05);
    return {body.Sample(p), walk.Speed(p), walk.Position(p), ticks};
}
void CheckJavaReference(const char* file) {
    std::ifstream input(file);
    CHECK(input.good());
    std::string line;
    int cases = 0, mismatches = 0;
    float largestError = 0;
    while (std::getline(input, line)) {
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream row(line);
        PlayerState s;
        int id, right, left;
        row >> id >> s.headYaw >> s.pitch >> s.walk >> s.speed >> s.age >> s.attack >> s.swim >>
            s.speedScale >> s.useTicks >> s.chargeTicks >> s.crouching >> s.riding >> s.gliding >>
            s.usingItem >> s.useLeft >> s.mainLeft >> s.attackLeft >> right >> left;
        s.swinging = true;
        s.right = static_cast<ArmPose>(right);
        s.left = static_cast<ArmPose>(left);
        const auto p = AnimatePlayer(s, PlayerModelVersion::Java263);
        const std::array<const Part*, 6> parts = {&p.head,    &p.body,     &p.rightArm,
                                                  &p.leftArm, &p.rightLeg, &p.leftLeg};
        bool match = true;
        for (int bone = 0; bone < 6; ++bone)
            for (int axis = 0; axis < 6; ++axis) {
                float expected = 0;
                row >> expected;
                CHECK(!row.fail());
                const float actual = axis < 3 ? parts[bone]->rotation[axis] : parts[bone]->offset[axis - 3];
                const float error = std::abs(actual - expected);
                largestError = std::max(largestError, error);
                if (error > .00003f) {
                    if (mismatches < 12)
                        std::cerr << "Java reference " << id << " bone " << bone << " axis " << axis << ": "
                                  << actual << " expected " << expected << "\n";
                    ++mismatches;
                    match = false;
                }
            }
        if (match)
            ++cases;
    }
    CHECK(cases == 400);
    CHECK(mismatches == 0);
    std::cout << "Java JAR reference: " << cases << "/400 poses, " << mismatches
              << " mismatched components, maximum error " << largestError << "\n";
}
void CheckJavaRootReference(const char* file) {
    std::ifstream input(file);
    CHECK(input.good());
    std::string line;
    int cases = 0, mismatches = 0;
    float largestError = 0;
    while (std::getline(input, line)) {
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream row(line);
        int id;
        float scale;
        RootState s;
        row >> id >> s.bodyYaw >> s.pitch >> s.age >> s.deathTicks >> s.swim >> s.glideTicks >> s.flightYaw >>
            scale >> s.height >> s.gliding >> s.spin >> s.sleeping >> s.inWater >> s.visuallySwimming >>
            s.flyingYaw >> s.upsideDown >> s.shaking >> s.bedDirection;
        auto matrix = PlayerRootTransform(s, scale) * glm::scale(glm::mat4(1), glm::vec3(scale / 16));
        bool match = true;
        for (int col = 0; col < 4; ++col)
            for (int axis = 0; axis < 4; ++axis) {
                float expected = 0;
                row >> expected;
                CHECK(!row.fail());
                const float error = std::abs(matrix[col][axis] - expected);
                largestError = std::max(largestError, error);
                if (error > .00003f) {
                    if (mismatches < 12)
                        std::cerr << "Java root " << id << " [" << col << "][" << axis
                                  << "]: " << matrix[col][axis] << " expected " << expected << "\n";
                    ++mismatches;
                    match = false;
                }
            }
        if (match)
            ++cases;
    }
    CHECK(cases == 120);
    CHECK(mismatches == 0);
    std::cout << "Java JAR roots: " << cases << "/120 matrices, maximum error " << largestError << "\n";
}
void CheckJava17Reference(const char* file) {
    std::ifstream input(file);
    CHECK(input.good());
    std::string line;
    int cases = 0, mismatches = 0;
    float largestError = 0;
    while (std::getline(input, line)) {
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream row(line);
        PlayerState s;
        int id, crouch, riding, held;
        row >> id >> s.headYaw >> s.pitch >> s.walk >> s.speed >> s.age >> s.attack >> crouch >> riding >>
            held;
        s.crouching = crouch != 0;
        s.riding = riding != 0;
        s.right = held == 0 ? ArmPose::Empty : held == 1 ? ArmPose::Item : ArmPose::Bow;
        s.usingItem = held == 2;
        const auto p = AnimatePlayerClassic(s);
        const std::array<const Part*, 6> parts = {&p.head,    &p.body,     &p.rightArm,
                                                  &p.leftArm, &p.rightLeg, &p.leftLeg};
        bool match = true;
        for (int bone = 0; bone < 6; ++bone)
            for (int axis = 0; axis < 6; ++axis) {
                float expected = 0;
                row >> expected;
                CHECK(!row.fail());
                const float actual = axis < 3 ? parts[bone]->rotation[axis] : parts[bone]->offset[axis - 3];
                const float error = std::abs(actual - expected);
                largestError = std::max(largestError, error);
                if (error > .0001f) {
                    if (mismatches < 12)
                        std::cerr << "Java 1.7 reference " << id << " bone " << bone << " axis " << axis
                                  << ": " << actual << " expected " << expected << "\n";
                    ++mismatches;
                    match = false;
                }
            }
        if (match)
            ++cases;
    }
    CHECK(cases == 400);
    CHECK(mismatches == 0);
    std::cout << "Java 1.7.10 JAR reference: " << cases << "/400 poses, maximum error " << largestError
              << "\n";
}
static glm::mat4 JavaRotation(glm::vec3 r) {
    return glm::rotate(glm::mat4(1), -r.z, glm::vec3(0, 0, 1)) *
           glm::rotate(glm::mat4(1), r.y, glm::vec3(0, 1, 0)) *
           glm::rotate(glm::mat4(1), -r.x, glm::vec3(1, 0, 0));
}

template <class Pos, class Head>
float RunClock(int fps, double seconds, Pos pos, Head head, float& maxOffset, bool swinging = false) {
    PlayerBodyClock clock;
    float body = 0;
    maxOffset = 0;
    for (int frame = 0; frame <= int(seconds * fps); ++frame) {
        const double t = double(frame) / fps;
        const auto [x, z] = pos(t);
        body = clock.Frame(x, z, head(t), frame == 0 ? 0.0 : 1.0 / fps, swinging, false, 0);
        if (frame > 0)
            maxOffset = std::max(maxOffset, std::abs(perlin::math::WrapDegrees(head(t) - body)));
    }
    return body;
}
// The matrix calls of Java 1.7, in the order its code makes them.
struct Gl {
    glm::mat4 m{1.0f};
    Gl& Translate(float x, float y, float z) {
        m = glm::translate(m, {x, y, z});
        return *this;
    }
    Gl& Rotate(float degrees, float x, float y, float z) {
        m = glm::rotate(m, glm::radians(degrees), {x, y, z});
        return *this;
    }
    Gl& Scale(float x, float y, float z) {
        m = glm::scale(m, {x, y, z});
        return *this;
    }
};
enum class Use { None, Consume, Block, Bow };
constexpr float kPi17 = 3.14159265f;
// ItemRenderer.renderItemInFirstPerson of 1.7.10 for a held item, up to the drawing of the item. equipped is equippedProgress and used is for how many ticks the item has been in use.
Gl Held17(float swing, float equipped, float partial, Use use, int used) {
    Gl g;
    const float root = std::sin(std::sqrt(swing) * kPi17);
    if (use == Use::Consume) {
        const float left = static_cast<float>(32 - used) - partial + 1.0f;
        const float done = 1.0f - left / 32.0f;
        const float ease = 1.0f - std::pow(left / 32.0f, 27.0f);
        g.Translate(0.0f, std::abs(std::cos(left / 4.0f * kPi17) * 0.1f) * (done > 0.2f ? 1.0f : 0.0f), 0.0f);
        g.Translate(ease * 0.6f, -ease * 0.5f, 0.0f).Rotate(ease * 90.0f, 0, 1, 0).Rotate(ease * 10.0f, 1, 0, 0).Rotate(ease * 30.0f, 0, 0, 1);
    } else if (use == Use::None) {
        g.Translate(-root * 0.4f, std::sin(std::sqrt(swing) * kPi17 * 2.0f) * 0.2f, -std::sin(swing * kPi17) * 0.2f);
    }
    g.Translate(0.7f * 0.8f, -0.65f * 0.8f - (1.0f - equipped) * 0.6f, -0.9f * 0.8f).Rotate(45.0f, 0, 1, 0);
    g.Rotate(-std::sin(swing * swing * kPi17) * 20.0f, 0, 1, 0).Rotate(-root * 20.0f, 0, 0, 1).Rotate(-root * 80.0f, 1, 0, 0);
    g.Scale(0.4f, 0.4f, 0.4f);
    if (use == Use::Block)
        g.Translate(-0.5f, 0.2f, 0.0f).Rotate(30.0f, 0, 1, 0).Rotate(-80.0f, 1, 0, 0).Rotate(60.0f, 0, 1, 0);
    if (use == Use::Bow) {
        g.Rotate(-18.0f, 0, 0, 1).Rotate(-12.0f, 0, 1, 0).Rotate(-8.0f, 1, 0, 0).Translate(-0.9f, 0.2f, 0.0f);
        const float drawn = 72000.0f - (static_cast<float>(72000 - used) - partial + 1.0f);
        float pull = drawn / 20.0f;
        pull = std::min((pull * pull + pull * 2.0f) / 3.0f, 1.0f);
        if (pull > 0.1f)
            g.Translate(0.0f, std::sin((drawn - 0.1f) * 1.3f) * 0.01f * (pull - 0.1f), 0.0f);
        g.Translate(0.0f, 0.0f, pull * 0.1f).Rotate(-335.0f, 0, 0, 1).Rotate(-50.0f, 0, 1, 0).Translate(0.0f, 0.5f, 0.0f);
        g.Scale(1.0f, 1.0f, 1.0f + pull * 0.2f).Translate(0.0f, -0.5f, 0.0f).Rotate(50.0f, 0, 1, 0).Rotate(335.0f, 0, 0, 1);
    }
    return g;
}
float Difference(const glm::mat4& a, const glm::mat4& b) {
    float largest = 0;
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j)
            largest = std::max(largest, std::abs(a[i][j] - b[i][j]));
    return largest;
}
void CheckClassicHand() {
    namespace classic = hand::classic;
    struct Case {
        const char* name;
        Use use;
        int used;
    };
    const Case cases[] = {{"sword or other item", Use::None, 0}, {"sword block", Use::Block, 3}, {"food, first tick", Use::Consume, 1}, {"food, tick 10", Use::Consume, 10}, {"food, tick 30", Use::Consume, 30}, {"bow, tick 1", Use::Bow, 1}, {"bow, tick 10", Use::Bow, 10}, {"bow, tick 16", Use::Bow, 16}, {"bow, tick 25", Use::Bow, 25}};
    for (const Case& c : cases) {
        float held = 0, block = 0, flat = 0;
        int count = 0;
        for (float swing : {0.0f, 0.25f, 0.5f, 0.8f})
            for (float equipped : {1.0f, 0.6f, 0.0f})
                for (float partial : {0.0f, 0.5f}) {
                    const Gl ref = Held17(swing, equipped, partial, c.use, c.used);
                    const glm::mat4 item = classic::Item({swing, 1.0f - equipped, partial, c.use == Use::Consume ? c.used : 0, c.use == Use::Bow ? c.used : 0, c.use == Use::Block});
                    held = std::max(held, Difference(item, ref.m));
                    // RenderBlocks.renderBlockAsItem
                    block = std::max(block, Difference(item * classic::Model(true), Gl(ref).Rotate(90.0f, 0, 1, 0).Translate(-0.5f, -0.5f, -0.5f).m));
                    // ItemRenderer.renderItem and renderItemIn2D: the corner of the sprite at (u, v) is at (1 - u, 1 - v) there, in a sheet from 0 to -1/16. Model turns the sheet round, so its two faces change places.
                    Gl sheet = ref;
                    sheet.Translate(0.0f, -0.3f, 0.0f).Scale(1.5f, 1.5f, 1.5f).Rotate(50.0f, 0, 1, 0).Rotate(335.0f, 0, 0, 1).Translate(-0.9375f, -0.0625f, 0.0f);
                    for (float u : {0.0f, 1.0f})
                        for (float v : {0.0f, 1.0f})
                            for (int front : {0, 1}) {
                                const glm::vec4 theirs = sheet.m * glm::vec4(1.0f - u, 1.0f - v, front ? -0.0625f : 0.0f, 1.0f);
                                const glm::vec4 ours = item * classic::Model(false) * glm::vec4(u, 1.0f - v, front ? 8.5f / 16.0f : 7.5f / 16.0f, 1.0f);
                                flat = std::max(flat, glm::length(glm::vec3(theirs - ours)));
                            }
                    ++count;
                }
        CHECK(held < 0.0001f);
        CHECK(block < 0.0001f);
        CHECK(flat < 0.0001f);
        std::cout << "1.7 hand, " << c.name << ": " << count << " poses, largest difference " << held << " in the matrix, " << block << " for a block, " << flat << " blocks at a sprite corner\n";
    }
    float arm = 0;
    for (float swing : {0.0f, 0.25f, 0.5f, 0.8f})
        for (float equipped : {1.0f, 0.4f}) {
            const float root = std::sin(std::sqrt(swing) * kPi17);
            Gl g;
            g.Translate(-root * 0.3f, std::sin(std::sqrt(swing) * kPi17 * 2.0f) * 0.4f, -std::sin(swing * kPi17) * 0.4f);
            g.Translate(0.8f * 0.8f, -0.75f * 0.8f - (1.0f - equipped) * 0.6f, -0.9f * 0.8f).Rotate(45.0f, 0, 1, 0);
            g.Rotate(root * 70.0f, 0, 1, 0).Rotate(-std::sin(swing * swing * kPi17) * 20.0f, 0, 0, 1);
            g.Translate(-1.0f, 3.6f, 3.5f).Rotate(120.0f, 0, 0, 1).Rotate(200.0f, 1, 0, 0).Rotate(-135.0f, 0, 1, 0).Translate(5.6f, 0.0f, 0.0f);
            arm = std::max(arm, Difference(classic::Arm(swing, 1.0f - equipped, 1.0f), g.m));
        }
    CHECK(arm < 0.0001f);
    std::cout << "1.7 empty hand: largest difference " << arm << "\n";
}
// ItemRenderer.updateEquippedItem and resetEquippedProgress of 1.7.10.
void CheckClassicEquip() {
    const auto item = [](const char* name) {
        ui::HudItem out;
        out.name = name;
        out.count = 1;
        return out;
    };
    const auto sword = item("minecraft:iron_sword"), stone = item("minecraft:stone");
    const auto run = [](hand::ClassicEquip& equip, const ui::HudItem& held, int slot, uint64_t look, bool reset, int ticks) {
        std::string out;
        for (int i = 0; i < ticks; ++i) {
            equip.Tick(held, slot, look, reset && i == 0);
            char value[64];
            std::snprintf(value, sizeof value, "%.1f %s; ", equip.height, equip.shown.name.c_str() + 10);
            out += value;
        }
        return out;
    };
    const auto start = [&] {
        return hand::ClassicEquip{sword, 0, 0, 1, 1.0f, 1.0f};
    };
    auto equip = start();
    const std::string change = run(equip, stone, 1, 2, false, 6);
    std::cout << "1.7 equip, another item: " << change << "\n";
    CHECK(change == "0.6 iron_sword; 0.2 iron_sword; 0.0 stone; 0.4 stone; 0.8 stone; 1.0 stone; ");
    equip = start();
    const std::string placed = run(equip, sword, 0, 1, true, 3);
    std::cout << "1.7 equip, reset by a right click: " << placed << "\n";
    CHECK(placed == "0.4 iron_sword; 0.8 iron_sword; 1.0 iron_sword; ");
    equip = start();
    const std::string twin = run(equip, sword, 1, 1, false, 6);
    std::cout << "1.7 equip, the same item in another slot: " << twin << "\n";
    CHECK(twin == "1.0 iron_sword; 0.6 iron_sword; 0.2 iron_sword; 0.0 iron_sword; 0.4 iron_sword; 0.8 iron_sword; ");
    equip = start();
    const std::string worn = run(equip, sword, 0, 7, false, 6);
    std::cout << "1.7 equip, durability changed by the server: " << worn << "\n";
    CHECK(worn == "0.6 iron_sword; 0.2 iron_sword; 0.0 iron_sword; 0.4 iron_sword; 0.8 iron_sword; 1.0 iron_sword; ");
}
// EntityLivingBase.getArmSwingAnimationEnd, swingItem and updateArmSwingProgress of 1.7.10.
void CheckClassicSwing() {
    struct Case {
        const char* name;
        int haste, fatigue, ticks;
    };
    for (const Case& c : {Case{"no effect", -1, -1, 6}, Case{"haste I", 0, -1, 5}, Case{"haste II", 1, -1, 4}, Case{"mining fatigue I", -1, 0, 8}, Case{"mining fatigue III", -1, 2, 12}, Case{"haste II and fatigue III", 1, 2, 4}}) {
        CHECK(hand::SwingTicks(6, c.haste, c.fatigue) == c.ticks);
        hand::Swing swing;
        swing.duration = c.ticks;
        swing.Start();
        std::string values;
        int ticks = 0;
        do {
            swing.Tick(c.ticks);
            char value[16];
            std::snprintf(value, sizeof value, "%.2f ", swing.anim);
            values += value;
        } while (swing.swinging && ++ticks < 40);
        // The first tick is at 0 and the one after the last part is back at 0.
        CHECK(ticks == c.ticks);
        std::cout << "1.7 swing, " << c.name << ": " << values << "\n";
    }
}
// EntityPlayer.onLivingUpdate of 1.7.10: the camera tilt follows the motion that is left after a tick of a jump.
void CheckClassicJumpTilt() {
    float motion = 0.42f, theirs = 0, ours = 0, moved = 0.42f;
    std::cout << "1.7 jump tilt in degrees:";
    for (int tick = 0; tick < 12; ++tick) {
        moved = motion;
        motion = (motion - 0.08f) * 0.98f;
        theirs += (std::atan(-motion * 0.2f) * 15.0f - theirs) * 0.8f;
        ours = jump_tilt::Tick(ours, false, (moved - 0.08f) * 0.98f);
        CHECK(Near(theirs, ours));
        std::cout << ' ' << ours;
    }
    std::cout << "\n";
}
int main(int argc, char** argv) {
    CheckClassicHand();
    CheckClassicEquip();
    CheckClassicSwing();
    CheckClassicJumpTilt();
    if (argc > 1)
        CheckJavaReference(argv[1]);
    if (argc > 2)
        CheckJavaRootReference(argv[2]);
    if (argc > 3)
        CheckJava17Reference(argv[3]);
    CHECK(Near(Turn(179, -179, 0.5f), 180));
    BodyRotation b;
    b.Reset(0);
    b.PlayerTick(0, 0, 40, false);
    CHECK(Near(b.current, 0));
    b.PlayerTick(0, 0, 100, false);
    CHECK(Near(b.current, 50));
    b.Reset(0);
    b.PlayerTick(0.1, 0, 0, false);
    CHECK(Near(b.current, -27));
    b.Reset(0);
    b.PlayerTick(0, -0.1, 0, false);
    CHECK(Near(b.current, 0));
    b.Reset(179);
    b.PlayerTick(0, 0, -179, true);
    CHECK(Near(b.current, 179.6f));
    b.Reset(0);
    for (int i = 0; i < 10; ++i)
        b.MobTick(0, 0, 0, 40);
    CHECK(Near(b.current, 0));
    for (int i = 0; i < 11; ++i)
        b.MobTick(0, 0, 0, 40);
    CHECK(Near(b.current, 40));
    b.Reset(0);
    b.MobTick(.1, 0, 90, 100);
    CHECK(Near(b.current, 90));
    {
        BodyRotation classic;
        classic.Reset(0);
        for (int i = 0; i < 60; ++i)
            classic.ClassicPlayerTick(0, -0.2, 0, false, true);
        CHECK(Near(perlin::math::WrapDegrees(classic.current), 0.0f, .01f));
        // Java 1.7 turns the torso after the feet when moving backward.
        classic.Reset(0);
        for (int i = 0; i < 60; ++i)
            classic.ClassicPlayerTick(0, -0.2, 0, false);
        CHECK(Near(std::abs(perlin::math::WrapDegrees(classic.current)), 60.0f, .01f));
        // A large head turn is still limited to the classic 75 degree separation.
        classic.Reset(0);
        classic.ClassicPlayerTick(0.2, 0, 0, false);
        CHECK(Near(classic.current, -27.0f));
        classic.Reset(0);
        classic.ClassicPlayerTick(0, 0, 100, false);
        CHECK(Near(classic.current, 25 + 75 * 0.2f));
    }
    WalkAnimation w;
    w.Tick(.1f, false);
    CHECK(Near(w.speed, .16f));
    CHECK(Near(w.Position(.5f), .08f));
    w.Tick(.1f, true);
    CHECK(Near(w.Position(1), 0));
    CHECK(Near(w.Speed(1), 0));
    const auto reference = Run(20);
    for (int fps : {10, 15, 30, 60, 144, 240}) {
        auto t = Run(fps);
        CHECK(t.ticks == 120);
        CHECK(Near(t.body, reference.body, .001f));
        CHECK(Near(t.speed, reference.speed, .001f));
        CHECK(Near(t.phase, reference.phase, .001f));
    }
    {

        float off;
        const auto still = [](double) {
            return std::pair{0.0, 0.0};
        };
        const float body = RunClock(
            60, 2, still,
            [](double t) {
                return float(std::min(t, 1.0) * 90);
            },
            off);
        CHECK(Near(body, 40, .01f));
        CHECK(off <= 54.51f);
        CHECK(off > 50.0f);
        RunClock(
            60, 2, still,
            [](double t) {
                return float(std::min(t, 1.0) * 40);
            },
            off);
        CHECK(Near(off, 40, .01f));

        const float back = RunClock(
            60, 3,
            [](double t) {
                return std::pair{0.0, -t * 4.3};
            },
            [](double) {
                return 0.0f;
            },
            off);
        CHECK(std::abs(perlin::math::WrapDegrees(back)) < .01f);

        const float strafe = RunClock(
            60, 3,
            [](double t) {
                return std::pair{t * 4.3, 0.0};
            },
            [](double) {
                return 0.0f;
            },
            off);
        CHECK(Near(strafe, -50, .01f));
        CHECK(off <= 50.01f);

        const float diag = RunClock(
            60, 3,
            [](double t) {
                return std::pair{t * 3.0, t * 3.0};
            },
            [](double) {
                return 0.0f;
            },
            off);
        CHECK(Near(diag, -45, .05f));

        const float swing = RunClock(
            60, 3,
            [](double t) {
                return std::pair{t * 4.3, 0.0};
            },
            [](double) {
                return 0.0f;
            },
            off, true);
        CHECK(std::abs(perlin::math::WrapDegrees(swing)) < .01f);

        RunClock(
            144, 3, still,
            [](double t) {
                return float(170 + t * 20);
            },
            off);
        CHECK(off <= 51.01f);

        const auto walk = [](double t) {
            return std::pair{std::sin(t) * 3.0, std::min(t, 2.0) * 2.0 - std::max(t - 3.0, 0.0) * 3.0};
        };
        const auto look = [](double t) {
            return float(t * 37.0);
        };
        const float ref = RunClock(20, 6, walk, look, off);
        for (int fps : {10, 15, 30, 60, 144, 240})
            CHECK(Near(perlin::math::WrapDegrees(RunClock(fps, 6, walk, look, off) - ref), 0, 1.0f));

        PlayerBodyClock c;
        c.Frame(0, 0, 0, 0, false, false, 0);
        for (int i = 0; i < 10; ++i)
            c.Frame(0, 0, 0, 0.05, false, false, 0);
        CHECK(Near(c.Frame(100, 0, 30, 0.05, false, false, 0), 30));

        c.Reset(0, 0, 0);
        float ride = 0;
        for (int i = 0; i < 40; ++i)
            ride = c.Frame(0, 0, 0, 0.05, false, true, 90);
        CHECK(Near(ride, 68, .1f));

        for (int i = 0; i < 40; ++i)
            ride = c.Frame(0, 0, 60, 0.05, false, true, 90);
        CHECK(Near(ride, 90, .1f));
    }
    PoseBlend blend;
    blend.Tick(true);
    CHECK(Near(blend.Sample(.5f), .045f));
    for (int i = 0; i < 20; ++i)
        blend.Tick(true);
    CHECK(Near(blend.current, 1));
    for (int i = 0; i < 20; ++i)
        blend.Tick(false);
    CHECK(Near(blend.current, 0));
    CHECK(Near(AdvanceAttack(0, .1f, .3f, true), .0001f));
    CHECK(Near(AdvanceAttack(.1f, .03f, .3f, false), .2f));
    CHECK(Near(AdvanceAttack(.9f, .1f, .3f, false), 0));
    PlayerState state;
    state.age = 0;
    auto p = AnimatePlayer(state);
    CHECK(Near(p.rightArm.rotation.z, .1f));
    CHECK(Near(p.leftArm.rotation.z, -.1f));
    state.speed = 1;
    p = AnimatePlayer(state);
    CHECK(Near(p.rightLeg.rotation.x, 1.4f));
    CHECK(Near(p.leftLeg.rotation.x, -1.4f));
    state.riding = true;
    p = AnimatePlayer(state);
    CHECK(Near(p.rightLeg.rotation.x, -1.4137167f));
    state.riding = false;
    state.crouching = true;
    state.attack = .3f;
    p = AnimatePlayer(state);
    CHECK(Near(p.head.offset.y, -4.2f));
    CHECK(Near(p.rightLeg.offset.y, -0.2f));
    CHECK(Near(p.leftLeg.offset.y, -0.2f));
    CHECK(Near(p.body.rotation.x, .5f));
    CHECK(std::abs(p.body.rotation.y) > .01f);
    attachable::GeometryLibrary lib;
    lib.Load(R"({"minecraft:geometry":[{"description":{"identifier":"geometry.test"},"bones":[
      {"name":"root"},{"name":"waist","parent":"root"},
      {"name":"body","parent":"waist","pivot":[0,24,0]},
      {"name":"head","parent":"body","pivot":[0,24,0]},
      {"name":"rightarm","parent":"body","pivot":[-5,22,0]},
      {"name":"rightsleeve","parent":"rightarm","pivot":[-5,22,0]},
      {"name":"leftarm","parent":"body","pivot":[5,22,0]},
      {"name":"rightleg","parent":"root","pivot":[-1.9,12,0]},
      {"name":"leftleg","parent":"root","pivot":[1.9,12,0]}]}]})");
    const auto* baseGeometry = lib.Find("geometry.test");
    CHECK(baseGeometry);
    {
        const emotes::Playback wave{emotes::Id::Wave, {}};
        const auto sample = emotes::Sample(wave, wave.started + std::chrono::milliseconds(610));
        PlayerPose waving{};
        sample.Blend(waving.rightArm.rotation, waving.leftArm.rotation, waving.head.rotation,
                     waving.body.rotation, waving.rightLeg.rotation, waving.leftLeg.rotation,
                     glm::radians(1.f));
        attachable::Pose classic, native;
        CHECK(ApplyPlayerPose(waving, baseGeometry, classic));
        sample.Blend(native["rightarm"].rotation, native["leftarm"].rotation, native["head"].rotation,
                     native["body"].rotation, native["rightleg"].rotation, native["leftleg"].rotation);
        for (const auto* pose : {&classic, &native}) {
            glm::mat4 arm, sleeve;
            glm::vec3 shoulder, unused;
            CHECK(attachable::BoneWorld(*baseGeometry, *pose, "rightarm", arm, shoulder));
            CHECK(attachable::BoneWorld(*baseGeometry, *pose, "rightsleeve", sleeve, unused));
            const glm::vec4 restHand(-6, 12, 0, 1);
            const auto hand = arm * restHand;
            CHECK(hand.y > shoulder.y && hand.x < shoulder.x);
            CHECK(glm::length(hand - sleeve * restHand) < .001f);
        }
    }
    for (bool armor : {false, true}) {
        attachable::Geometry geometry = *baseGeometry;
        if (armor) {
            int torso = 0;
            for (size_t i = 0; i < geometry.bones.size(); ++i)
                if (geometry.bones[i].name == "body")
                    torso = int(i);
            for (auto& bone : geometry.bones)
                if (bone.name == "rightleg" || bone.name == "leftleg")
                    bone.parent = torso;
        } else {
            for (auto& bone : geometry.bones)
                if (bone.name == "rightarm" || bone.name == "leftarm")
                    bone.pivot.y -= .5f;
        }
        const auto* g = &geometry;
        for (float swim : {0.0f, .3f, 1.0f})
            for (float phase : {0.0f, 13.999f, 14.001f, 21.999f, 22.001f, 25.999f}) {
                state.swim = swim;
                state.walk = phase;
                state.headYaw = 50;
                state.pitch = 35;
                p = AnimatePlayer(state);
                attachable::Pose pose;
                pose["root"].rotation = {20, 30, 40};
                pose["rightsleeve"].rotation = {60, 0, 0};
                CHECK(ApplyPlayerPose(p, g, pose));
                std::array<std::pair<const char*, const Part*>, 6> parts = {{{"head", &p.head},
                                                                             {"body", &p.body},
                                                                             {"rightarm", &p.rightArm},
                                                                             {"leftarm", &p.leftArm},
                                                                             {"rightleg", &p.rightLeg},
                                                                             {"leftleg", &p.leftLeg}}};
                for (auto [name, part] : parts) {
                    glm::mat4 actual;
                    glm::vec3 pivot;
                    CHECK(attachable::BoneWorld(*g, pose, name, actual, pivot));
                    const glm::mat4 expected = glm::translate(glm::mat4(1), part->offset + pivot) *
                                               JavaRotation(part->rotation) *
                                               glm::translate(glm::mat4(1), -pivot);
                    for (int i = 0; i < 4; ++i)
                        for (int j = 0; j < 4; ++j)
                            CHECK(Near(actual[i][j], expected[i][j], .003f));
                }
                glm::mat4 arm, sleeve;
                glm::vec3 pivot;
                attachable::BoneWorld(*g, pose, "rightarm", arm, pivot);
                attachable::BoneWorld(*g, pose, "rightsleeve", sleeve, pivot);
                for (int i = 0; i < 4; ++i)
                    for (int j = 0; j < 4; ++j)
                        CHECK(Near(arm[i][j], sleeve[i][j]));
            }
    }
    p = {};
    p.head.rotation = {0.3f, 1.5707963268f, -0.2f};
    attachable::Pose singularPose;
    CHECK(ApplyPlayerPose(p, baseGeometry, singularPose));
    glm::mat4 actual;
    glm::vec3 pivot;
    attachable::BoneWorld(*baseGeometry, singularPose, "head", actual, pivot);
    auto expected = glm::translate(glm::mat4(1), pivot) * JavaRotation(p.head.rotation) *
                    glm::translate(glm::mat4(1), -pivot);
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j)
            CHECK(Near(actual[i][j], expected[i][j], .003f));
    state = {};
    state.usingItem = true;
    state.right = ArmPose::Bow;
    p = AnimatePlayer(state);
    CHECK(Near(p.rightArm.rotation.x, -1.5707964f));
    CHECK(Near(p.leftArm.rotation.x, -1.5707964f));
    state.right = ArmPose::Block;
    state.left = ArmPose::Item;
    state.pitch = 30;
    state.headYaw = 20;
    p = AnimatePlayer(state);
    CHECK(Near(p.rightArm.rotation.x, -0.9424779f));
    CHECK(Near(p.rightArm.rotation.y, -0.5235988f));
    CHECK(Near(p.leftArm.rotation.x, 0));
    state.right = ArmPose::Spyglass;
    state.pitch = 90;
    p = AnimatePlayer(state);
    CHECK(Near(p.rightArm.rotation.z, 0));
    attachable::Pose empty;
    CHECK(!ApplyPlayerPose(p, nullptr, empty));
    std::cout << (failures ? "FAIL " : "PASS ")
              << "entity animation (20 Hz timing, body/head rotation, player poses and bone hierarchy)\n";
    return failures ? 1 : 0;
}
