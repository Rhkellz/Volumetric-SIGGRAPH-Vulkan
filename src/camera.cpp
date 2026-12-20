#include "camera.h"

Camera::Camera(glm::vec3 new_pos, float init_theta, float init_phi, glm::vec3 new_world_up, float FOV) {
    theta = init_theta;
    phi = init_phi;
    _FOV = FOV;

    _pos = new_pos;
    world_up = new_world_up;

    _forward = glm::vec3(cos(theta) * cos(phi), sin(phi), cos(phi) * sin(theta));
    _forward = glm::normalize(_forward);
    _right = glm::normalize(glm::cross(_forward, glm::normalize(world_up)));
    _up = glm::normalize(glm::cross(_right, _forward));

    _is_initialized = true;
}

void Camera::cam_update(float mouse_x, float mouse_y) {

    if (first_mouse) {
        last_mouse_x = mouse_x;
        last_mouse_y = mouse_y;
        first_mouse = false;
    }

    float dx = mouse_x - last_mouse_x;
    float dy = mouse_y - last_mouse_y;
    dx *= mouse_sens;
    dy *= mouse_sens;

    if (std::abs(dx) < 0.001 && std::abs(dy) < 0.001) {
        dx = 0.0;
        dy = 0.0;
    }

    theta += dx;
    phi -= dy;

    const float limit = glm::half_pi<float>() - 0.0001f;
    phi = glm::clamp(phi, -limit, limit);

    last_mouse_x = mouse_x;
    last_mouse_y = mouse_y;

    _forward = glm::vec3(cos(theta) * cos(phi), sin(phi), cos(phi) * sin(theta));
    _forward = glm::normalize(_forward);
    _right = glm::normalize(glm::cross(_forward, glm::normalize(world_up)));
    _up = glm::normalize(glm::cross(_right, _forward));

    glm::mat4 roll_rot = glm::rotate(glm::mat4(1.0), roll, _forward);
    _right = glm::vec3(roll_rot * glm::vec4(_right, 0.0));
    _up = glm::vec3(roll_rot * glm::vec4(_up, 0.0));
}