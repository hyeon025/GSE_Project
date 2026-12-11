#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "IsometricView.h"

enum class CharacterFacing : std::uint32_t
{
    Front,
    Back,
    Left,
    Right,
    FrontLeft,
    FrontRight,
    BackLeft,
    BackRight
};

inline IsometricView::Point FacingDirection(CharacterFacing facing)
{
    static constexpr IsometricView::Point directions[] = {
        {0, 1}, {0, -1}, {-1, 0}, {1, 0},
        {-1, 1}, {1, 1}, {-1, -1}, {1, -1}
    };
    return directions[static_cast<unsigned>(facing)];
}

struct CharacterMotion
{
    CharacterFacing facing = CharacterFacing::Front;
    double phase = 0;
    double stepPhase = 0, deltaX = 0, deltaY = 0;
    bool moving = false;
    bool sprinting = false;
    static constexpr unsigned IdlePose = 8;
    static constexpr unsigned SeatedPose = 9;
    static constexpr double Cycle = 6.283185307179586;
    // Gameplay strides in world units. Keep the existing actor speeds and map scale.
    static constexpr double WalkStride = 85, RunStride = 92;

    void Update(double inputX, double inputY, double travelX, double travelY, bool run = false)
    {
        deltaX = travelX;
        deltaY = travelY;
        double travel = std::hypot(deltaX, deltaY);
        moving = travel > .001;
        sprinting = moving && run;
        double x = moving ? deltaX : inputX;
        double y = moving ? deltaY : inputY;
        // Choose the nearest of the eight visible directions using actual travel.
        const auto projected = IsometricView::Project({x, y, 0});
        if (std::abs(projected.x) > .0001 || std::abs(projected.y) > .0001)
        {
            static constexpr CharacterFacing octants[] = {
                CharacterFacing::Front, CharacterFacing::FrontRight, CharacterFacing::Right,
                CharacterFacing::BackRight, CharacterFacing::Back, CharacterFacing::BackLeft,
                CharacterFacing::Left, CharacterFacing::FrontLeft
            };
            const long index = std::lround(std::atan2(projected.x, projected.y) / (Cycle / 8));
            facing = octants[(index + 8) % 8];
        }
        stepPhase = moving ? travel / (sprinting ? RunStride : WalkStride) * Cycle : 0;
        // Retain the cycle through a stop and Walk/Run changes; no random world-time pose on restart.
        phase = std::fmod(phase + stepPhase, Cycle);
    }

    CharacterMotion Interpolated(double alpha) const
    {
        CharacterMotion result = *this;
        alpha = std::max(0.0, std::min(1.0, alpha));
        result.phase = std::fmod(phase - stepPhase * (1 - alpha), Cycle);
        if (result.phase < 0)
        {
            result.phase += Cycle;
        }
        return result;
    }

    double ClipPhase() const
    {
        return phase / Cycle;
    }

    unsigned Pose() const
    {
        return moving ? static_cast<unsigned>(ClipPhase() * 8) % 8 : IdlePose;
    }

    const char* Clip(bool shooting = false) const
    {
        if (moving) return sprinting ? "Run" : "Walk";
        return shooting ? "Attack" : "Idle";
    }

    void Stop()
    {
        sprinting = false;
        moving = false;
        phase = 0;
        stepPhase = deltaX = deltaY = 0;
    }
};
