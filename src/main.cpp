#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <stb_image_write.h>

#include <algorithm>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <string>
#include <vector>

#include "Ballistics.h"
#include "Camera.h"
#include "GBuffer.h"
#include "Ibl.h"
#include "Model.h"
#include "Particles.h"
#include "PostFx.h"
#include "Physics.h"
#include "Shader.h"
#include "ShadowMap.h"
#include "Zombie.h"

#include <memory>

namespace {

// Unit cube, 36 vertices: position (xyz) + normal (xyz). Used for the floor.
const float kCube[] = {
    // -Z
    -0.5f,-0.5f,-0.5f, 0,0,-1,  0.5f, 0.5f,-0.5f, 0,0,-1,  0.5f,-0.5f,-0.5f, 0,0,-1,
     0.5f, 0.5f,-0.5f, 0,0,-1, -0.5f,-0.5f,-0.5f, 0,0,-1, -0.5f, 0.5f,-0.5f, 0,0,-1,
    // +Z
    -0.5f,-0.5f, 0.5f, 0,0,1,   0.5f,-0.5f, 0.5f, 0,0,1,   0.5f, 0.5f, 0.5f, 0,0,1,
     0.5f, 0.5f, 0.5f, 0,0,1,  -0.5f, 0.5f, 0.5f, 0,0,1,  -0.5f,-0.5f, 0.5f, 0,0,1,
    // -X
    -0.5f, 0.5f, 0.5f, -1,0,0, -0.5f, 0.5f,-0.5f, -1,0,0, -0.5f,-0.5f,-0.5f, -1,0,0,
    -0.5f,-0.5f,-0.5f, -1,0,0, -0.5f,-0.5f, 0.5f, -1,0,0, -0.5f, 0.5f, 0.5f, -1,0,0,
    // +X
     0.5f, 0.5f, 0.5f, 1,0,0,   0.5f,-0.5f,-0.5f, 1,0,0,   0.5f, 0.5f,-0.5f, 1,0,0,
     0.5f,-0.5f,-0.5f, 1,0,0,   0.5f, 0.5f, 0.5f, 1,0,0,   0.5f,-0.5f, 0.5f, 1,0,0,
    // -Y
    -0.5f,-0.5f,-0.5f, 0,-1,0,  0.5f,-0.5f,-0.5f, 0,-1,0,  0.5f,-0.5f, 0.5f, 0,-1,0,
     0.5f,-0.5f, 0.5f, 0,-1,0, -0.5f,-0.5f, 0.5f, 0,-1,0, -0.5f,-0.5f,-0.5f, 0,-1,0,
    // +Y
    -0.5f, 0.5f,-0.5f, 0,1,0,   0.5f, 0.5f, 0.5f, 0,1,0,   0.5f, 0.5f,-0.5f, 0,1,0,
     0.5f, 0.5f, 0.5f, 0,1,0,  -0.5f, 0.5f,-0.5f, 0,1,0,  -0.5f, 0.5f, 0.5f, 0,1,0,
};

void glfwError(int code, const char* msg) { std::fprintf(stderr, "GLFW %d: %s\n", code, msg); }

float axis(GLFWwindow* w, int pos, int neg) {
    return float(glfwGetKey(w, pos) == GLFW_PRESS) - float(glfwGetKey(w, neg) == GLFW_PRESS);
}

// Scales and moves a model so it is ~2 units tall/wide and stands on the origin.
glm::mat4 fitToUnit(const Model& model) {
    const glm::vec3 size = model.boundsMax - model.boundsMin;
    const float extent = std::max({size.x, size.y, size.z, 1e-4f});
    const glm::vec3 base((model.boundsMin.x + model.boundsMax.x) * 0.5f, model.boundsMin.y,
                         (model.boundsMin.z + model.boundsMax.z) * 0.5f);
    return glm::scale(glm::mat4(1.0f), glm::vec3(2.0f / extent)) * glm::translate(glm::mat4(1.0f), -base);
}

bool saveScreenshot(const char* path, int w, int h) {
    std::vector<unsigned char> pixels(size_t(w) * size_t(h) * 3);
    glReadBuffer(GL_BACK);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    stbi_flip_vertically_on_write(1); // GL rows start at the bottom
    return stbi_write_png(path, w, h, 3, pixels.data(), w * 3) != 0;
}

int run(int argc, char** argv) {
    std::string modelPath; // empty = zombie demo
    std::string skinPath;
    std::string envPath; // empty = procedural sky
    const char* screenshotPath = nullptr;
    bool ballisticsReport = false;
    std::string demoName, demoDir; // --demo: record a scripted clip as PNG frames
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--screenshot" && i + 1 < argc) screenshotPath = argv[++i];
        else if (arg == "--skin" && i + 1 < argc) skinPath = argv[++i];
        else if (arg == "--ballistics-report") ballisticsReport = true;
        else if (arg == "--demo" && i + 2 < argc) {
            demoName = argv[++i];
            demoDir = argv[++i];
        }        else if (arg == "--env" && i + 1 < argc) envPath = argv[++i];
        else if (arg == "--export-skin" && i + 1 < argc) {
            const bool ok = Zombie::exportDefaultSkin(argv[++i]);
            std::printf(ok ? "Wrote %s\n" : "Could not write %s\n", argv[i]);
            return ok ? 0 : 1;
        } else modelPath = arg;
    }

    glfwSetErrorCallback(glfwError);
    if (!glfwInit()) return 1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);


    // Demo clips record in the largest 16:9 area the monitor shows, in a borderless window at its top-left corner.
    // Keeping 16:9 keeps every camera angle identical to the default 1280x720 window (the vertical FOV is fixed).
    int winW = 1280, winH = 720;
    if (!demoName.empty()) {
        if (const GLFWvidmode* mode = glfwGetVideoMode(glfwGetPrimaryMonitor())) {
            winW = mode->width;
            winH = winW * 9 / 16;
            if (winH > mode->height) {
                winH = mode->height;
                winW = winH * 16 / 9;
            }
        }
        glfwWindowHint(GLFW_DECORATED, GLFW_FALSE);
        glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);
    }
    GLFWwindow* window = glfwCreateWindow(winW, winH, "Marrow", nullptr, nullptr);
    if (window && !demoName.empty()) glfwSetWindowPos(window, 0, 0);
    if (!window) { glfwTerminate(); return 1; }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    glewExperimental = GL_TRUE;
    if (glewInit() != GLEW_OK) { std::fprintf(stderr, "glewInit failed\n"); return 1; }
    std::printf("OpenGL %s | %s\n", glGetString(GL_VERSION), glGetString(GL_RENDERER));

    glEnable(GL_DEPTH_TEST);
    // Attribute 3 (voxel layer look) is only supplied by the zombie; everything else reads this constant (= textured).
    glVertexAttrib4f(3, 0.0f, 0.0f, 0.0f, 0.0f);
    glEnable(GL_CULL_FACE);
    glEnable(GL_MULTISAMPLE);

    GLuint vao, vbo;
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof kCube, kCube, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);
    const GLuint whiteTex = makeWhiteTexture();

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr; // don't litter imgui.ini next to the exe
    // Bake the font at 2x so the panel stays sharp when scaled up for big windows.
    constexpr float kFontOversample = 2.0f;
    ImFontConfig fontCfg;
    fontCfg.SizePixels = 13.0f * kFontOversample;
    ImGui::GetIO().Fonts->AddFontDefault(&fontCfg);
    float uiScale = 0.0f;
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 460 core");

    int exitCode = 0;
    {
        Shader lit(shaderPath("lit.vert"), shaderPath("gbuffer.frag")); // geometry pass: surfaces into the G-buffer
        Shader deferredLight(shaderPath("fullscreen.vert"), shaderPath("deferred_light.frag"));
        GBuffer gbuffer;
        constexpr size_t kMaxPointLights = 64; // matches deferred_light.frag
        Shader depth(shaderPath("depth.vert"), shaderPath("depth.frag"));
        ShadowMap shadowMap(2048);
        Particles fx(vbo);
        PostFx post; // MSAA happens in its HDR target, so the window itself needs none
        const Ibl ibl(envPath, vao); // bakes once; restores depth test and culling
        {
            int w, h;
            glfwGetFramebufferSize(window, &w, &h);
            glViewport(0, 0, w, h);
        }        constexpr float kShadowRadius = 7.5f; // covers the 10x10 floor at any sun angle
        std::unique_ptr<Model> model;
        glm::mat4 fit(1.0f);
        if (!modelPath.empty()) {
            model = std::make_unique<Model>(modelPath);
            fit = fitToUnit(*model);
        }

        // Physics world: the floor plus the zombie's parts (zombie demo only).
        Physics physics;
        physics.addBox({5.0f, 0.05f, 5.0f}, {0, -0.55f, 0}, glm::quat(1, 0, 0, 0), JPH::EMotionType::Static);
        std::unique_ptr<Zombie> zombie;
        if (!model) {
            zombie = std::make_unique<Zombie>(skinPath);
            zombie->reset(physics, 0.0f);
        }
        constexpr float kStep = 1.0f / 60.0f;

        // Fires every caliber straight into a fresh head, torso, arm and leg and prints what happened, to check tuning.
        if (zombie && ballisticsReport) {
            for (Zombie::Part part : {Zombie::Head, Zombie::Torso, Zombie::ArmL, Zombie::LegL})
                for (int cal = 0; cal < kCaliberCount; ++cal) {
                    zombie->reset(physics, 0.0f);
                    const glm::vec3 target = zombie->partCenter(part, physics);
                    std::vector<Projectile> shot{fireRound(cal, target + glm::vec3(0, 0, 3), {0, 0, -1})};
                    ShotLog log;
                    while (!shot.empty()) {
                        stepProjectiles(shot, kStep, zombie.get(), physics, log, nullptr);
                        std::erase_if(shot, [](const Projectile& r) { return !r.alive; });
                    }
                    const Zombie::Zone zone = part == Zombie::Head ? Zombie::ZoneHead : part == Zombie::Torso ? Zombie::ZoneThorax : part == Zombie::ArmL ? Zombie::ZoneArmL : Zombie::ZoneLegL;
                    const float thoraxBleed = zombie->health(Zombie::ZoneThorax).bleedInternal + zombie->health(Zombie::ZoneThorax).bleedExternal;
                    const Zombie::Health& h = zombie->health(zone);
                    std::printf("%-6s %-10s %6.0f J in  %5.0f J out  %4d voxels  %d frags  %d debris  %-12s  %3.0f/%3.0f HP  bleed %.1f/s  thorax bleed %.1f/s%s%s\n",
                                part == Zombie::Head ? "head" : part == Zombie::Torso ? "torso" : part == Zombie::ArmL ? "arm" : "leg", kCalibers[cal].name, log.energyIn,
                                log.energyOut, log.voxelsDestroyed, log.fragments, log.debris, log.energyOut > 0 ? "exits" : "stops inside", h.hp, h.maxHp,
                                h.bleedInternal + h.bleedExternal, thoraxBleed, zombie->dead() ? "  DEAD" : "",
                                part != Zombie::Head && part != Zombie::Torso && !zombie->attached(part) ? "  OFF" : "");
                }
            // Spillover: a second round into a blacked-out leg spreads its damage over every part with health left.
            zombie->reset(physics, 0.0f);
            for (int shot = 0; shot < 2; ++shot) {
                std::vector<Projectile> rounds{fireRound(2, zombie->partCenter(Zombie::LegL, physics) + glm::vec3(0, 0.1f * shot - 0.1875f, 3), {0, 0, -1})};
                ShotLog log;
                while (!rounds.empty()) {
                    stepProjectiles(rounds, kStep, zombie.get(), physics, log, nullptr);
                    std::erase_if(rounds, [](const Projectile& r) { return !r.alive; });
                }
                std::printf("7.62 #%d into left leg:", shot + 1);
                for (int z = 0; z < Zombie::ZoneCount; ++z)
                    std::printf("  %s %.0f", Zombie::zoneName(Zombie::Zone(z)), zombie->health(Zombie::Zone(z)).hp);
                std::printf("%s\n", zombie->dead() ? "  DEAD" : "");
            }
            // Shooting a limb that has already come off must not hurt the zombie.
            zombie->reset(physics, 0.0f);
            auto shootAt = [&](int cal, const glm::vec3& target) {
                std::vector<Projectile> rounds{fireRound(cal, target + glm::vec3(0, 0, 3), {0, 0, -1})};
                ShotLog log;
                while (!rounds.empty()) {
                    stepProjectiles(rounds, kStep, zombie.get(), physics, log, nullptr);
                    std::erase_if(rounds, [](const Projectile& r) { return !r.alive; });
                }
                return log;
            };
            shootAt(3, zombie->partCenter(Zombie::LegL, physics) + glm::vec3(0, 0.1525f, 0)); // .50 at the hip: the whole leg comes off
            for (int i = 0; i < 3; ++i) physics.step(kStep);       // it is loose now, but still roughly upright
            auto total = [&] {
                float hp = 0.0f;
                for (int z = 0; z < Zombie::ZoneCount; ++z) hp += zombie->health(Zombie::Zone(z)).hp;
                return hp;
            };
            const float before = total();
            std::printf("after the .50 at the hip: left leg attached=%d, dead=%d\n", int(zombie->attached(Zombie::LegL)), int(zombie->dead()));
            // 7.62 into the severed leg, well below the .50's wound so it hits fresh tissue
            const ShotLog legShot = shootAt(2, zombie->partCenter(Zombie::LegL, physics) - glm::vec3(0, 0.1f, 0));
            std::printf("7.62 into the severed leg (attached=%d, %d voxels destroyed): total health %.0f -> %.0f\n",
                        int(zombie->attached(Zombie::LegL)), legShot.voxelsDestroyed, before, total());

            // Crawling without legs: both legs shot off at the hips (and, second time, both arms blacked out too),
            // then only movement (no bleeding) for 6 s.
            for (bool blackArms : {false, true}) {
                zombie->reset(physics, 0.0f);
                for (Zombie::Part leg : {Zombie::LegL, Zombie::LegR})
                    shootAt(3, zombie->partCenter(leg, physics) + glm::vec3(0, 0.1525f, 0));
                if (blackArms)
                    for (Zombie::Part arm : {Zombie::ArmL, Zombie::ArmR}) shootAt(0, zombie->partCenter(arm, physics)); // 9mm: enough at 10 HP
                glm::vec3 start(0.0f);
                float t = 0.0f;
                for (int i = 0; i < 6 * 60; ++i, t += kStep) {
                    zombie->drive(physics, t, kStep, {0, 0, 7}, true);
                    physics.step(kStep);
                    if (i == 2 * 60) start = zombie->partCenter(Zombie::Torso, physics); // fallen and settled by now
                }
                const glm::vec3 end = zombie->partCenter(Zombie::Torso, physics);
                std::printf("both legs off (attached %d%d), arms %.0f/%.0f HP: crawling=%d, crawled %.2f m in 4 s%s\n",
                            int(zombie->attached(Zombie::LegL)), int(zombie->attached(Zombie::LegR)),
                            zombie->health(Zombie::ZoneArmL).hp, zombie->health(Zombie::ZoneArmR).hp,
                            int(zombie->crawling()), glm::length(glm::vec2(end.x - start.x, end.z - start.z)),
                            zombie->dead() ? "  DEAD" : "");
            }

            // Debris: hits near an edge, or close together, cut pieces free.
            for (auto [label, part, cal, offset, shots] :
                 {std::tuple{"50 grazing the head", Zombie::Head, 3, glm::vec3(0.2f, 0.05f, 0), 1},
                  std::tuple{"50 grazing a torso corner", Zombie::Torso, 3, glm::vec3(0.21f, 0.3f, 0), 1},
                  std::tuple{"50 through the left arm", Zombie::ArmL, 3, glm::vec3(0.0f), 1},
                  std::tuple{"50 through the right leg", Zombie::LegR, 3, glm::vec3(0.0f), 1}}) {
                zombie->reset(physics, 0.0f);
                int debris = 0, destroyed = 0;
                for (int s = 0; s < shots; ++s) {
                    const ShotLog log = shootAt(cal, zombie->partCenter(part, physics) + offset * (s == 0 ? 1.0f : -1.0f));
                    debris += log.debris;
                    destroyed += log.voxelsDestroyed;
                }
                std::printf("%-30s %4d voxels destroyed, %d debris chunks, limb attached=%d\n", label, destroyed, debris,
                            int(part == Zombie::Head || part == Zombie::Torso || zombie->attached(part)));
            }

            // Bleeding out: one 7.62 through the thorax, then nothing but bleeding until it dies.
            zombie->reset(physics, 0.0f);
            {
                std::vector<Projectile> rounds{fireRound(2, zombie->partCenter(Zombie::Torso, physics) + glm::vec3(0, 0.1f, 3), {0, 0, -1})};
                ShotLog log;
                while (!rounds.empty()) {
                    stepProjectiles(rounds, kStep, zombie.get(), physics, log, nullptr);
                    std::erase_if(rounds, [](const Projectile& r) { return !r.alive; });
                }
                float t = 0.0f;
                while (!zombie->dead() && t < 600.0f) {
                    zombie->bleed(physics, kStep);
                    t += kStep;
                }
                std::printf("7.62 through the thorax, then bleeding: %s after %.0f s\n",
                            zombie->dead() ? (zombie->bledOut() ? "bled out" : "died") : "still alive", t);
            }

            // Kickback by caliber: a round into the chest of a zombie standing still, then of one walking at the
            // shooter (+Z). The head should rock back (-Z), the body slide back and the walk stall, more for bigger
            // rounds. The .50 kills, so its numbers are the ragdoll being thrown.
            for (int cal = 0; cal < kCaliberCount; ++cal) {
                float rock = 0.0f, slide = 0.0f, stall = 0.0f;
                for (bool walking : {false, true}) {
                    zombie->reset(physics, 0.0f);
                    float t = 0.0f;
                    const glm::vec3 shooter = zombie->partCenter(Zombie::Torso, physics) + glm::vec3(0, 0, 7);
                    if (walking) // get into stride first
                        for (; t < 1.0f; t += kStep) {
                            zombie->drive(physics, t, kStep, shooter, true);
                            physics.step(kStep);
                        }
                    const glm::vec3 head0 = zombie->partCenter(Zombie::Head, physics), torso0 = zombie->partCenter(Zombie::Torso, physics);
                    std::vector<Projectile> rounds{fireRound(cal, torso0 + glm::vec3(0, 0.1f, 3), {0, 0, -1})};
                    ShotLog log;
                    // Ground gained is read off the thighs: the rocked-back torso springing forward isn't a step.
                    auto hips = [&] { return 0.5f * (zombie->partCenter(Zombie::LegL, physics).z + zombie->partCenter(Zombie::LegR, physics).z); };
                    float lastZ = hips();
                    for (int i = 0; i < 120; ++i, t += kStep) {
                        stepProjectiles(rounds, kStep, zombie.get(), physics, log, nullptr);
                        std::erase_if(rounds, [](const Projectile& r) { return !r.alive; });
                        zombie->drive(physics, t, kStep, shooter, walking);
                        physics.step(kStep);
                        const glm::vec3 torso = zombie->partCenter(Zombie::Torso, physics);
                        if (!walking)
                            rock = std::max(rock, (head0.z - zombie->partCenter(Zombie::Head, physics).z) - (torso0.z - torso.z));
                        else if (hips() <= lastZ + 1e-4f)
                            stall += kStep; // not gaining ground on the shooter
                        if (walking) lastZ = hips();
                    }
                    if (!walking) slide = torso0.z - zombie->partCenter(Zombie::Torso, physics).z;
                }
                std::printf("%-10s into the chest: head rocks back %.2f m beyond the body, body slides back %.2f m, walk stalls %.2f s%s\n",
                            kCalibers[cal].name, rock, slide, stall, zombie->dead() ? "  DEAD" : "");
            }
            // An off-centre hit twists it: a 7.62 through the right side of the chest (below the arm it holds out)
            // should turn the upper body.
            {
                zombie->reset(physics, 0.0f);
                auto facing = [&] {
                    const glm::vec3 z = glm::mat3(physics.transform(zombie->body(Zombie::Torso)))[2];
                    return std::atan2(z.x, z.z);
                };
                const float yaw0 = facing();
                const glm::vec3 chest = zombie->partCenter(Zombie::Torso, physics) + glm::vec3(0.17f, 0.05f, 0);
                std::vector<Projectile> rounds{fireRound(2, chest + glm::vec3(0, 0, 3), {0, 0, -1})};
                ShotLog log;
                float twist = 0.0f, t = 0.0f;
                for (int i = 0; i < 60; ++i, t += kStep) {
                    stepProjectiles(rounds, kStep, zombie.get(), physics, log, nullptr);
                    std::erase_if(rounds, [](const Projectile& r) { return !r.alive; });
                    zombie->drive(physics, t, kStep, chest + glm::vec3(0, 0, 7), false);
                    physics.step(kStep);
                    twist = std::max(twist, std::abs(std::remainder(facing() - yaw0, glm::two_pi<float>())));
                }
                std::printf("7.62 through the right side of the chest: upper body twists up to %.0f degrees\n", glm::degrees(twist));
            }
            // Knockdown: a .50 through the arm doesn't kill, but it should put the zombie on the floor, and with its legs
            // intact it should get back up and walk on. A 7.62 never knocks it down.
            for (int cal : {2, 3}) {
                zombie->reset(physics, 0.0f);
                const glm::vec3 arm = zombie->partCenter(Zombie::ArmL, physics);
                std::vector<Projectile> rounds{fireRound(cal, arm + glm::vec3(0, 0, 3), {0, 0, -1})};
                ShotLog log;
                float t = 0.0f, lowest = zombie->partCenter(Zombie::Torso, physics).y, upAt = -1.0f;
                bool wentDown = false;
                for (int i = 0; i < 6 * 60; ++i, t += kStep) {
                    stepProjectiles(rounds, kStep, zombie.get(), physics, log, nullptr);
                    std::erase_if(rounds, [](const Projectile& r) { return !r.alive; });
                    zombie->drive(physics, t, kStep, arm + glm::vec3(0, 0, 7), true);
                    physics.step(kStep);
                    lowest = std::min(lowest, zombie->partCenter(Zombie::Torso, physics).y);
                    wentDown |= zombie->fallen();
                    if (wentDown && !zombie->fallen() && upAt < 0.0f) upAt = t;
                }
                std::printf("%-10s through the left arm: knocked down=%d (torso down to %.2f m), back up after %.1f s, crawling=%d%s\n",
                            kCalibers[cal].name, int(wentDown), lowest, upAt, int(zombie->crawling()), zombie->dead() ? "  DEAD" : "");
            }
            return 0;
        }
        float simTime = 0.0f, accumulator = 0.0f;
        bool wasFiring = false, wasResetting = false;
        std::vector<Projectile> rounds;
        ShotLog shotLog;
        int caliber = 0;
        float timeScale = 1.0f; // slow motion, so rounds can be watched in flight
        bool zombieWalks = true;
        float exposure = 1.0f, bloomStrength = 0.04f;
        bool bloomOn = true, fxaaOn = true, pointLightsOn = true;
        size_t pointLightCount = 0;

        Camera cam;
        double lastX = 0, lastY = 0, lastTime = glfwGetTime();
        glfwGetCursorPos(window, &lastX, &lastY);
        int frame = 0;

        // Tweakable from the debug panel.
        float sunAngle = 5.2f, sunHeight = 0.33f, skyLight = 1.0f, shadowBias = 0.0015f;
        bool sunMoving = true, shadows = true;
        glm::vec3 lightColor(1.0f, 0.95f, 0.9f);
        float lightIntensity = 3.5f, floorMetallic = 0.0f, floorRoughness = 0.5f, zombieRoughness = 0.85f;

        // Scripted runs (--screenshot, --demo) use fixed time steps so the output is reproducible.
        const bool scripted = screenshotPath || !demoName.empty();
        int demoFrames = 0; // simulation frames at 60 Hz; every third one is saved, so clips play back at 20 fps
        if (!demoName.empty()) {
            if (!zombie) throw std::runtime_error("--demo needs the zombie scene (no model path)");
            demoFrames = demoName == "destruction" ? 420 : demoName == "slowmo" ? 300 : demoName == "layers" ? 420
                       : demoName == "lighting" ? 330 : 0;
            if (demoFrames == 0) throw std::runtime_error("Unknown demo '" + demoName + "' (destruction, slowmo, layers, lighting)");
            std::filesystem::create_directories(demoDir);
        }

        while (!glfwWindowShouldClose(window)) {
            // Screenshot mode uses fixed time steps so the image is reproducible.
            const float dt = scripted ? kStep : std::min(float(glfwGetTime() - lastTime), 0.1f);
            lastTime = glfwGetTime();
            glfwPollEvents();
            // The panel scales with the window: 1.0 at the default 720 px height.
            int logicalW, logicalH;
            glfwGetWindowSize(window, &logicalW, &logicalH);
            if (const float s = std::clamp(float(logicalH) / 720.0f, 0.75f, 3.0f); logicalH > 0 && s != uiScale) {
                uiScale = s;
                ImGuiStyle style; // ScaleAllSizes compounds, so start from a fresh style each time
                ImGui::StyleColorsDark(&style);
                style.ScaleAllSizes(uiScale);
                ImGui::GetStyle() = style;
                ImGui::GetIO().FontGlobalScale = uiScale / kFontOversample;
            }
            ImGui_ImplOpenGL3_NewFrame();
            ImGui_ImplGlfw_NewFrame();
            ImGui::NewFrame();
            // Mouse/keys over the panel belong to the panel, not the scene.
            const bool uiMouse = ImGui::GetIO().WantCaptureMouse, uiKeys = ImGui::GetIO().WantCaptureKeyboard;
            if (!uiKeys && glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS) glfwSetWindowShouldClose(window, true);

            // Left click fires the selected caliber through the crosshair; 1-4 pick the caliber; R reassembles.
            const bool firing = !uiMouse && glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
            // Rounds leave a muzzle below-right of the eye (so tracers are visible) and cross the crosshair at the
            // zero distance, like a sighted-in rifle.
            constexpr float kZeroDistance = 7.0f;
            const glm::vec3 camUp = glm::cross(cam.right(), cam.front());
            const glm::vec3 muzzle = cam.position + cam.right() * 0.12f - camUp * 0.1f + cam.front() * 0.3f;
            auto fireAt = [&](int cal, const glm::vec3& point) {
                rounds.push_back(fireRound(cal, muzzle, point - muzzle));
                fx.muzzle(muzzle, glm::normalize(point - muzzle));
            };
            if (firing && !wasFiring) fireAt(caliber, cam.position + cam.front() * kZeroDistance);
            wasFiring = firing;
            for (int i = 0; i < kCaliberCount && !uiKeys; ++i)
                if (glfwGetKey(window, GLFW_KEY_1 + i) == GLFW_PRESS) caliber = i;
            const bool resetting = !uiKeys && glfwGetKey(window, GLFW_KEY_R) == GLFW_PRESS;
            if (zombie && resetting && !wasResetting) {
                zombie->reset(physics, simTime);
                fx.clear();
            }
            wasResetting = resetting;

            // Demo clips for the README, each with its own camera. Some fire from a shooter standing away from the
            // camera, so the tracers cross the frame instead of flying straight away from it.
            if (!demoName.empty()) {
                auto aimCamera = [&](const glm::vec3& from, const glm::vec3& at) {
                    cam.position = from;
                    const glm::vec3 look = glm::normalize(at - from);
                    cam.yaw = glm::degrees(std::atan2(look.z, look.x));
                    cam.pitch = glm::degrees(std::asin(look.y));
                };
                auto fireFrom = [&](int cal, const glm::vec3& from, const glm::vec3& at) {
                    rounds.push_back(fireRound(cal, from, at - from));
                    fx.muzzle(from, glm::normalize(at - from));
                };
                if (demoName == "destruction") { // walks in, takes a 7.62 to the chest, loses a leg to a .50, crawls
                    aimCamera({2.7f, 1.25f, 4.1f}, {0.0f, 0.1f, 1.1f});
                    if (frame == 40) fireAt(2, zombie->partCenter(Zombie::Torso, physics) - glm::vec3(0, 0.15f, 0)); // stomach
                    if (frame == 110) fireAt(3, zombie->partCenter(Zombie::ShinL, physics)); // shin, below the torso from this angle
                } else if (demoName == "slowmo") { // tracers at 1% speed, then the impacts at 8%, seen from the side
                    timeScale = frame < 62 ? 0.01f : 0.08f;
                    zombieWalks = false;
                    aimCamera({3.4f, 1.0f, 2.4f}, {0.0f, 0.5f, 2.0f});
                    if (frame == 10) {
                        const glm::vec3 shooter(0.3f, 1.4f, 6.5f);
                        fireFrom(3, shooter, zombie->partCenter(Zombie::ArmR, physics));
                        fireFrom(2, shooter, zombie->partCenter(Zombie::Torso, physics));
                    }
                } else if (demoName == "layers") { // close orbit while stripping skin, muscle, then organs
                    zombieWalks = false;
                    zombie->setLayerVisible(Zombie::Skin, frame < 90);
                    zombie->setLayerVisible(Zombie::Muscle, frame < 180);
                    zombie->setLayerVisible(Zombie::Organ, frame < 270);
                    const glm::vec3 target = zombie->partCenter(Zombie::Torso, physics);
                    const float a = 0.6f + float(frame) * 0.011f;
                    aimCamera(target + glm::vec3(std::sin(a) * 2.2f, 0.35f, std::cos(a) * 2.2f), target);
                } else if (demoName == "lighting") { // dusk: muzzle flashes and tracers light the floor and the zombie
                    skyLight = 0.04f;
                    lightIntensity = 0.15f;
                    timeScale = 0.3f;
                    zombieWalks = false;
                    aimCamera({-3.2f, 0.9f, 3.6f}, {0.0f, 0.2f, 1.2f});
                    if (frame >= 20 && (frame - 20) % 30 == 0)
                        fireFrom(0, {0.8f, 1.4f, 5.0f}, zombie->partCenter(Zombie::Torso, physics));
                }
            }
            // Scripted shots so the screenshot shows what each caliber does.
            if (zombie && screenshotPath && frame == 10)
                for (auto [part, cal] : {std::pair{Zombie::LegL, 3}, {Zombie::Torso, 0}})
                    fireAt(cal, zombie->partCenter(part, physics));

            // Fixed real-time steps; the time scale shrinks how much simulated time each one covers.
            accumulator += dt;
            while (accumulator >= kStep) {
                const float step = kStep * timeScale;
                simTime += step;
                if (zombie) {
                    zombie->drive(physics, simTime, step, cam.position, zombieWalks);
                    zombie->bleed(physics, step);
                }
                physics.step(step);
                stepProjectiles(rounds, step, zombie.get(), physics, shotLog, &fx);
                fx.update(step);
                accumulator -= kStep;
            }
            const double now = screenshotPath && model ? 0.8 : simTime;

            // Hold right mouse to look around; WASD + Q/E to fly.
            double x, y;
            glfwGetCursorPos(window, &x, &y);
            const bool looking = !uiMouse && glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS;
            glfwSetInputMode(window, GLFW_CURSOR, looking ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
            if (looking) cam.look(float(x - lastX), float(y - lastY));
            lastX = x; lastY = y;
            if (!uiKeys)
                cam.move({axis(window, GLFW_KEY_D, GLFW_KEY_A), axis(window, GLFW_KEY_E, GLFW_KEY_Q),
                          axis(window, GLFW_KEY_W, GLFW_KEY_S)}, dt);

            if (demoName.empty()) { // demo clips show the scene, the health overlay and the crosshair only
                ImGui::SetNextWindowPos({10, 10}, ImGuiCond_FirstUseEver);
                ImGui::Begin("Debug", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
                ImGui::Text("%.1f FPS (%.2f ms)", ImGui::GetIO().Framerate, 1000.0f / ImGui::GetIO().Framerate);
                // One tab per tool; Lighting is the base every other tab builds on.
                if (ImGui::BeginTabBar("Tools")) {
                    if (ImGui::BeginTabItem("Lighting")) {
                        ImGui::SeparatorText("Sun");
                        ImGui::Checkbox("Orbit", &sunMoving);
                        ImGui::SliderAngle("Angle", &sunAngle, 0.0f, 360.0f);
                        ImGui::SliderFloat("Height", &sunHeight, 0.2f, 5.0f);
                        ImGui::ColorEdit3("Colour", &lightColor.x);
                        ImGui::SliderFloat("Intensity", &lightIntensity, 0.0f, 10.0f);
                        ImGui::SeparatorText("Environment");
                        ImGui::TextDisabled("%s", ibl.source().c_str());
                        ImGui::SliderFloat("Sky light", &skyLight, 0.0f, 2.0f);
                        ImGui::SeparatorText("Post");
                        ImGui::SliderFloat("Exposure", &exposure, 0.1f, 4.0f, "%.2f", ImGuiSliderFlags_Logarithmic);
                        ImGui::Checkbox("Bloom", &bloomOn);
                        ImGui::SliderFloat("Bloom strength", &bloomStrength, 0.0f, 0.2f, "%.3f");
                        ImGui::Checkbox("FXAA", &fxaaOn);
                        ImGui::Checkbox("Point lights", &pointLightsOn);
                        ImGui::SameLine();
                        ImGui::TextDisabled("%zu active", pointLightCount);                    ImGui::SeparatorText("Shadows");
                        ImGui::Checkbox("Enabled", &shadows);
                        ImGui::SliderFloat("Bias", &shadowBias, 0.0f, 0.01f, "%.4f");
                        ImGui::SeparatorText("Materials");
                        ImGui::SliderFloat("Floor metallic", &floorMetallic, 0.0f, 1.0f);
                        ImGui::SliderFloat("Floor roughness", &floorRoughness, 0.0f, 1.0f);
                        if (zombie) ImGui::SliderFloat("Model roughness", &zombieRoughness, 0.0f, 1.0f);
                        ImGui::EndTabItem();
                    }
                    if (ImGui::BeginTabItem("Ballistics")) {
                        ImGui::SeparatorText("Caliber (keys 1-4)");
                        for (int i = 0; i < kCaliberCount; ++i) {
                            ImGui::RadioButton(kCalibers[i].name, &caliber, i);
                            ImGui::SameLine(110.0f * uiScale);
                            ImGui::TextDisabled("%6.0f J  %4.0f m/s", kCalibers[i].energy, kCalibers[i].velocity);
                        }
                        ImGui::SliderFloat("Time scale", &timeScale, 0.01f, 1.0f, "%.2f", ImGuiSliderFlags_Logarithmic);
                        ImGui::TextDisabled("%d particles", fx.count());
                        ImGui::SeparatorText("Last hit");
                        if (shotLog.caliber < 0) {
                            ImGui::TextDisabled("No hits yet");
                        } else {
                            ImGui::Text("%s: %.0f J in, %.0f J out", kCalibers[shotLog.caliber].name, shotLog.energyIn, shotLog.energyOut);
                            ImGui::Text("%s, %d voxels destroyed", shotLog.energyOut > 0.0f ? "Went through" : "Stopped inside", shotLog.voxelsDestroyed);
                            ImGui::Text("%d fragments, %d debris chunks", shotLog.fragments, shotLog.debris);
                        }
                        ImGui::EndTabItem();
                    }
                    if (zombie && ImGui::BeginTabItem("Zombie")) {
                        ImGui::Checkbox("Walk toward camera", &zombieWalks);
                        ImGui::SeparatorText("Show layers");
                        for (auto [layer, label] : {std::pair{Zombie::Skin, "Skin"}, {Zombie::Muscle, "Muscle"}, {Zombie::Bone, "Bone"}, {Zombie::Organ, "Organs"}})
                            if (bool on = zombie->layerVisible(layer); ImGui::Checkbox(label, &on)) zombie->setLayerVisible(layer, on);
                        if (ImGui::Button("Reassemble (R)")) {
                            zombie->reset(physics, simTime);
                            fx.clear();
                        }
                        ImGui::EndTabItem();
                    }
                    ImGui::EndTabBar();
                }
                ImGui::End();
            }

            // Health overlay, pinned to the top-right corner.
            if (zombie) {
                const ImGuiViewport* vp = ImGui::GetMainViewport();
                ImGui::SetNextWindowPos({vp->Pos.x + vp->Size.x - 10.0f * uiScale, vp->Pos.y + 10.0f * uiScale}, ImGuiCond_Always, {1.0f, 0.0f});
                ImGui::SetNextWindowBgAlpha(0.6f);
                ImGui::Begin("Health", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
                                                    ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
                ImGui::TextUnformatted(zombie->dead() ? (zombie->bledOut() ? "Health: bled out" : "Health: dead") : zombie->fallen() ? "Health: down" : "Health");
                ImGui::Separator();
                for (int z = 0; z < Zombie::ZoneCount; ++z) {
                    const Zombie::Health& h = zombie->health(Zombie::Zone(z));
                    const bool lost = z >= Zombie::ZoneArmL && !zombie->attached(Zombie::Part(z - 1));
                    char label[32];
                    if (lost) std::snprintf(label, sizeof label, "lost");
                    else if (h.hp > 0.0f || z == Zombie::ZoneHead || z == Zombie::ZoneThorax)
                        std::snprintf(label, sizeof label, "%.0f / %.0f", h.hp, h.maxHp);
                    else std::snprintf(label, sizeof label, "blacked out");
                    ImGui::ProgressBar(lost ? 0.0f : h.hp / h.maxHp, {120.0f * uiScale, 0.0f}, label);
                    ImGui::SameLine();
                    ImGui::TextUnformatted(Zombie::zoneName(Zombie::Zone(z)));
                    if (const float rate = h.bleedInternal + h.bleedExternal; rate > 0.0f && !lost) {
                        ImGui::SameLine();
                        ImGui::TextColored({1.0f, 0.35f, 0.3f, 1.0f}, "bleeding %.1f/s (%.1f internal)", rate, h.bleedInternal);
                    }
                }
                ImGui::End();
            }

            // Crosshair at the screen centre, where rounds go.
            {
                const ImVec2 c = ImGui::GetMainViewport()->GetCenter();
                const float s = 7.0f * uiScale;
                ImDrawList* dl = ImGui::GetForegroundDrawList();
                for (auto [colour, width] : {std::pair{IM_COL32(0, 0, 0, 160), 3.0f}, {IM_COL32(255, 255, 255, 230), 1.5f}}) {
                    dl->AddLine({c.x - s, c.y}, {c.x + s, c.y}, colour, width * uiScale);
                    dl->AddLine({c.x, c.y - s}, {c.x, c.y + s}, colour, width * uiScale);
                }
            }

            int fbw, fbh;
            glfwGetFramebufferSize(window, &fbw, &fbh);
            if (fbw == 0 || fbh == 0) { ImGui::EndFrame(); continue; } // minimized
            // Draws everything with the given shader; used for both the shadow and the main pass.
            auto drawScene = [&](const Shader& s) {
                glActiveTexture(GL_TEXTURE2); // metallic-roughness: white = use the factors as-is
                glBindTexture(GL_TEXTURE_2D, whiteTex);
                glActiveTexture(GL_TEXTURE0);
                glBindTexture(GL_TEXTURE_2D, whiteTex);
                s.set("uModel", glm::scale(glm::translate(glm::mat4(1), {0, -0.55f, 0}), {10, 0.1f, 10}));
                s.set("uBaseColor", glm::vec4(0.6f, 0.6f, 0.6f, 1.0f));
                s.set("uMetallic", floorMetallic);
                s.set("uRoughness", floorRoughness);
                glBindVertexArray(vao);
                glDrawArrays(GL_TRIANGLES, 0, 36); // floor

                if (model) { // slowly turning on the floor
                    const glm::mat4 turn =
                        glm::rotate(glm::translate(glm::mat4(1), {0, -0.5f, 0}), float(now) * 0.4f, {0, 1, 0});
                    model->draw(s, turn * fit);
                }
                if (zombie) {
                    s.set("uMetallic", 0.0f);
                    s.set("uRoughness", zombieRoughness);
                    zombie->draw(s, physics);
                }
            };

            // Sun slowly circling at a fixed height so shadows sweep across the floor.
            if (sunMoving && !(screenshotPath && model)) sunAngle = std::fmod(sunAngle + dt * 0.15f, glm::two_pi<float>());
            const glm::vec3 lightDir = glm::normalize(glm::vec3(std::cos(sunAngle), sunHeight, std::sin(sunAngle)));
            const glm::mat4 lightSpace = ShadowMap::lightSpace(lightDir, kShadowRadius);

            if (shadows) {
                shadowMap.beginDepthPass();
                depth.use();
                depth.set("uLightSpace", lightSpace);
                drawScene(depth);
                shadowMap.endDepthPass(fbw, fbh);
            }

            // Geometry pass: every surface writes what it is made of into the G-buffer; no lighting yet.
            const glm::mat4 view = cam.view(), proj = cam.projection(float(fbw) / float(fbh));
            gbuffer.begin(fbw, fbh);
            lit.use();
            lit.set("uView", view);
            lit.set("uProj", proj);
            lit.set("uCameraPos", cam.position);
            lit.set("uLightDir", lightDir); // for the sun disc on the sky
            lit.set("uLightColor", lightColor);
            lit.set("uLightIntensity", lightIntensity);
            lit.set("uMetallicRoughnessTex", 2);
            ibl.bind(3); // env, irradiance, prefiltered, BRDF LUT on units 3-6
            lit.set("uEnvMap", 3);
            lit.set("uSkyLight", skyLight);
            lit.set("uDrawSun", int(envPath.empty()));
            lit.set("uEmissive", 0.0f);

            // Sky (with the sun disc): the inside of a big cube centred on the camera, drawn first
            // without depth writes so the scene covers it.
            lit.set("uSky", 1);
            lit.set("uModel", glm::scale(glm::translate(glm::mat4(1), cam.position), glm::vec3(50.0f)));
            glCullFace(GL_FRONT);
            glDepthMask(GL_FALSE);
            glBindVertexArray(vao);
            glDrawArrays(GL_TRIANGLES, 0, 36);
            glDepthMask(GL_TRUE);
            glCullFace(GL_BACK);
            lit.set("uSky", 0);
            drawScene(lit);

            fx.draw(lit);

            // Tracers: a glowing streak behind each round, 1-3 m depending on how far it moved this step.
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, whiteTex);
            lit.set("uBaseColor", glm::vec4(0.0f, 0.0f, 0.0f, 1.0f));
            lit.set("uGlow", glm::vec3(6.0f, 2.5f, 0.6f));
            glBindVertexArray(vao);
            for (const Projectile& r : rounds) {
                const glm::vec3 seg = r.pos - r.prev;
                const float stepLen = glm::length(seg);
                if (stepLen < 1e-4f) continue;
                const glm::vec3 dir = seg / stepLen;
                const float len = std::min(std::clamp(stepLen, 1.0f, 3.0f), glm::length(r.pos - r.origin));
                const glm::vec3 side = glm::normalize(glm::cross(std::abs(dir.y) > 0.99f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0), dir));
                const glm::vec3 up = glm::cross(dir, side);
                lit.set("uModel", glm::mat4(glm::vec4(side * 0.006f, 0), glm::vec4(up * 0.006f, 0), glm::vec4(dir * len, 0),
                                            glm::vec4(r.pos - dir * len * 0.5f, 1)));
                glDrawArrays(GL_TRIANGLES, 0, 36);
            }
            lit.set("uGlow", glm::vec3(0.0f));

            // Point lights: the zombie's eye, every round in flight, and glowing particles (flash, sparks).
            std::vector<glm::vec4> lightPosRadius;
            std::vector<glm::vec3> lightColour;
            if (pointLightsOn) {
                if (zombie) {
                    lightPosRadius.push_back(glm::vec4(zombie->eyePosition(physics), 0.8f));
                    lightColour.push_back({0.25f, 0.6f, 0.5f});
                }
                for (const Projectile& r : rounds)
                    if (lightPosRadius.size() < kMaxPointLights) {
                        lightPosRadius.push_back(glm::vec4(r.pos, 2.0f));
                        lightColour.push_back({2.0f, 0.8f, 0.2f});
                    }
                fx.collectLights(lightPosRadius, lightColour, kMaxPointLights);
            }
            pointLightCount = lightPosRadius.size();

            // Lighting pass: one fullscreen triangle lights every pixel from the G-buffer, into the HDR target.
            post.begin(fbw, fbh);
            deferredLight.use();
            gbuffer.bind(7); // albedo/metal, normal/rough, emission, depth on units 7-10
            deferredLight.set("gAlbedoMetal", 7);
            deferredLight.set("gNormalRough", 8);
            deferredLight.set("gEmission", 9);
            deferredLight.set("gDepth", 10);
            deferredLight.set("uInvViewProj", glm::inverse(proj * view));
            deferredLight.set("uCameraPos", cam.position);
            deferredLight.set("uLightDir", lightDir);
            deferredLight.set("uLightColor", lightColor);
            deferredLight.set("uLightIntensity", lightIntensity);
            shadowMap.bind(1);
            deferredLight.set("uShadowMap", 1);
            deferredLight.set("uLightSpace", lightSpace);
            deferredLight.set("uShadows", int(shadows));
            deferredLight.set("uShadowBias", shadowBias);
            deferredLight.set("uSkyLight", skyLight);
            deferredLight.set("uIrradianceMap", 4);
            deferredLight.set("uPrefilterMap", 5);
            deferredLight.set("uBrdfLut", 6);
            deferredLight.set("uPrefilterMaxLod", float(Ibl::kPrefilterMips - 1));
            deferredLight.set("uPointCount", int(lightPosRadius.size()));
            if (!lightPosRadius.empty()) {
                deferredLight.set("uPointPosRadius", lightPosRadius.data(), int(lightPosRadius.size()));
                deferredLight.set("uPointColor", lightColour.data(), int(lightColour.size()));
            }
            gbuffer.drawFullscreen();

            post.end(exposure, bloomOn ? bloomStrength : 0.0f, fxaaOn); // onto the window; the panel draws on top
            ImGui::Render();
            ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

            // Model shots need a few frames for the driver to settle; zombie shots wait for limbs to fly.
            if (!demoName.empty()) {
                if (frame % 3 == 0) {
                    char name[32];
                    std::snprintf(name, sizeof name, "/frame_%04d.png", frame / 3);
                    if (!saveScreenshot((demoDir + name).c_str(), fbw, fbh)) throw std::runtime_error("Cannot write " + demoDir + name);
                }
                if (++frame >= demoFrames) break;
            }
            if (screenshotPath && ++frame == (zombie ? 40 : 3)) {
                if (saveScreenshot(screenshotPath, fbw, fbh)) std::printf("Saved %s\n", screenshotPath);
                else { std::fprintf(stderr, "Could not write %s\n", screenshotPath); exitCode = 1; }
                break;
            }
            glfwSwapBuffers(window);
        }
    } // GL objects destroyed while the context still exists

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();

    glDeleteTextures(1, &whiteTex);
    glDeleteBuffers(1, &vbo);
    glDeleteVertexArrays(1, &vao);
    glfwDestroyWindow(window);
    glfwTerminate();
    return exitCode;
}

} // namespace

int main(int argc, char** argv) {
    try {
        return run(argc, argv);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "Fatal: %s\n", e.what());
        glfwTerminate();
        return 1;
    }
}
