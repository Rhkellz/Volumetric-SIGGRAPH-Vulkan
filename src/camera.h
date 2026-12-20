#pragma once

#include "common.h"

class Camera {
public:

    Camera(glm::vec3 new_pos, float new_theta, float new_phi, glm::vec3 world_up, float FOV);
    Camera() {};

    void move_forward() {
        if (!_is_initialized) return;
        _pos = _pos + _forward * move_speed;
    }

    void move_backward() {
        if (!_is_initialized) return;
        _pos = _pos - _forward * move_speed;
    }
    
    void move_right() {
        if (!_is_initialized) return;
        _pos = _pos + _right * move_speed;
    }

    void move_left() {
        if (!_is_initialized) return;
        _pos = _pos - _right * move_speed;
    }

    void move_up() {
        if (!_is_initialized) return;
        _pos = _pos + _up * move_speed;
    }

    void move_down() {
        if (!_is_initialized) return;
        _pos = _pos - _up * move_speed;
    }

    void rotate_right() {
        if (!_is_initialized) return;
        roll += rot_speed;
    }

    void rotate_left() {
        if (!_is_initialized) return;
        roll -= rot_speed;
    }

    void cam_update(float mouse_x, float mouse_y);

    CameraData getData() {
        CameraData data;
        data.camera_pos = _pos;
        data.camera_forward = _forward;
        data.camera_up = _up;
        data.camera_right = _right;
        data.FOV = _FOV;

        return data;
    }

    float move_speed = 0.10;
    float rot_speed = 0.02;
    float _FOV = 90.0;

    float last_mouse_x;
    float last_mouse_y;
private:
    bool _is_initialized = false;

    glm::vec3 _pos;
    
    glm::vec3 _forward;
    glm::vec3 _right;
    glm::vec3 _up;

    glm::vec3 world_up;
    float roll = 0.0;

    float theta;
    float phi;

    bool first_mouse;
    float mouse_sens = 0.007;
};