#pragma once
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>

// Fly camera. Yaw/pitch in degrees; input handling lives in main so this stays windowing-agnostic.
struct Camera {
    glm::vec3 position{0.0f, 1.5f, 5.0f};
    float yaw = -90.0f;
    float pitch = -15.0f;
    float fov = 60.0f;
    float speed = 4.0f;
    float sensitivity = 0.12f;

    glm::vec3 front() const {
        const float y = glm::radians(yaw), p = glm::radians(pitch);
        return glm::normalize(glm::vec3(std::cos(y) * std::cos(p), std::sin(p), std::sin(y) * std::cos(p)));
    }
    glm::vec3 right() const { return glm::normalize(glm::cross(front(), glm::vec3(0, 1, 0))); }

    glm::mat4 view() const { return glm::lookAt(position, position + front(), glm::vec3(0, 1, 0)); }
    glm::mat4 projection(float aspect) const { return glm::perspective(glm::radians(fov), aspect, 0.1f, 100.0f); }

    // dir: x = right, y = up, z = forward, each in [-1, 1]
    void move(const glm::vec3& dir, float dt) {
        position += (right() * dir.x + glm::vec3(0, 1, 0) * dir.y + front() * dir.z) * speed * dt;
    }
    void look(float dx, float dy) {
        yaw += dx * sensitivity;
        pitch = std::clamp(pitch - dy * sensitivity, -89.0f, 89.0f);
    }
};
