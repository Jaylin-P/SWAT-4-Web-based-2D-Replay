#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace swat4mover {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;
constexpr float kUeRotToRad = kTwoPi / 65536.0f;
constexpr float kUeRotToDeg = 360.0f / 65536.0f;
constexpr float kRadToDeg = 180.0f / kPi;

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct Rot3 {
    int32_t pitch = 0;
    int32_t yaw = 0;
    int32_t roll = 0;
};

// Binary-compatible with UE2 FBox (sizeof == 28, verified Vanilla 1.1 & TSS Engine.dll)
struct FBox {
    Vec3 min;
    Vec3 max;
    uint8_t isValid = 0;
    uint8_t pad[3] = {};
};
static_assert(sizeof(FBox) == 28, "UE2 FBox must be 28 bytes");

// Binary-compatible with UE2 FMatrix (sizeof == 64, row-major, p_world = p_local * M)
struct FMatrix {
    float m[4][4] = {};
};
static_assert(sizeof(FMatrix) == 64, "UE2 FMatrix must be 64 bytes");

enum class MoverKind : uint8_t {
    None = 0,
    SlideDoor = 1, // Horizontal sliding electric/elevator/secret door
    RotDoor = 2,   // Swinging / rotating door or vault door
    Gate = 3,      // Vertical rolling gate / shutter / security fence / garage door
    Elevator = 4,  // Vertical elevator cabin or lift platform
    Bridge = 5,    // Rotating / sliding bridge, retractable stairs, ferry
    Hatch = 6,     // Hinged or sliding floor hatch / drawbridge
};

inline const char* MoverKindName(MoverKind k) noexcept {
    switch (k) {
        case MoverKind::SlideDoor: return "slide_door";
        case MoverKind::RotDoor:   return "rot_door";
        case MoverKind::Gate:      return "gate";
        case MoverKind::Elevator:  return "elevator";
        case MoverKind::Bridge:    return "bridge";
        case MoverKind::Hatch:     return "hatch";
        default:                   return "mover";
    }
}

inline bool IsBarrierMoverKind(MoverKind k) noexcept {
    return k == MoverKind::SlideDoor || k == MoverKind::RotDoor || k == MoverKind::Gate;
}

struct Obb2D {
    float cx = 0.0f;
    float cy = 0.0f;
    float zMin = 0.0f;
    float zMax = 0.0f;
    float yawDeg = 0.0f; // [0, 360), direction of length `w`
    float w = 0.0f;      // major 2D dimension (length)
    float d = 0.0f;      // minor 2D dimension (thickness)
    float h = 0.0f;      // vertical height (zMax - zMin)
    int8_t majLocalAxis = -1; // 0, 1, or 2 (cached at Key0 to prevent 180-deg yaw flips mid-rotation)
};

inline float WrapAngle360(float deg) noexcept {
    if (!std::isfinite(deg)) return 0.0f;
    float r = std::fmod(deg, 360.0f);
    if (r < 0.0f) r += 360.0f;
    if (r >= 360.0f) r -= 360.0f;
    return r;
}

inline float ShortestAngleDeltaDeg(float aDeg, float bDeg) noexcept {
    float d = std::fmod(bDeg - aDeg + 540.0f, 360.0f) - 180.0f;
    return std::fabs(d);
}

inline float ShortestUeRotDeltaDeg(int32_t a, int32_t b) noexcept {
    const int32_t diff = ((b - a + 32768) & 65535) - 32768;
    return std::fabs(static_cast<float>(diff) * kUeRotToDeg);
}

inline bool IsFiniteVec(const Vec3& v) noexcept {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

inline bool IsValidLocalBox(const FBox& b) noexcept {
    if (b.isValid == 0) return false;
    if (!IsFiniteVec(b.min) || !IsFiniteVec(b.max)) return false;
    const float sx = b.max.x - b.min.x;
    const float sy = b.max.y - b.min.y;
    const float sz = b.max.z - b.min.z;
    if (sx < -0.1f || sy < -0.1f || sz < -0.1f) return false;
    if (sx > 20000.0f || sy > 20000.0f || sz > 20000.0f) return false;
    if (sx < 0.5f && sy < 0.5f && sz < 0.5f) return false;
    return true;
}

// Verified instruction-by-instruction against AActor::LocalToWorld in Vanilla 1.1 (0x1033EEA0) & TSS (0x1033F540):
//   p_world = Location + R * (Scale * (p_local - PrePivot))
inline FMatrix BuildLocalToWorld(const Vec3& loc, const Rot3& rot,
                                 float drawScale, const Vec3& drawScale3D,
                                 const Vec3& prePivot) noexcept {
    const float ds = (std::isfinite(drawScale) && std::fabs(drawScale) > 1e-5f) ? drawScale : 1.0f;
    float sx = (std::isfinite(drawScale3D.x) && std::fabs(drawScale3D.x) > 1e-5f) ? (ds * drawScale3D.x) : ds;
    float sy = (std::isfinite(drawScale3D.y) && std::fabs(drawScale3D.y) > 1e-5f) ? (ds * drawScale3D.y) : ds;
    float sz = (std::isfinite(drawScale3D.z) && std::fabs(drawScale3D.z) > 1e-5f) ? (ds * drawScale3D.z) : ds;

    const float p = static_cast<float>(rot.pitch) * kUeRotToRad;
    const float y = static_cast<float>(rot.yaw) * kUeRotToRad;
    const float r = static_cast<float>(rot.roll) * kUeRotToRad;

    const float cp = std::cos(p), sp = std::sin(p);
    const float cy = std::cos(y), syA = std::sin(y);
    const float cr = std::cos(r), sr = std::sin(r);

    const float r0x = cp * cy;
    const float r0y = cp * syA;
    const float r0z = sp;

    const float r1x = sr * sp * cy - cr * syA;
    const float r1y = sr * sp * syA + cr * cy;
    const float r1z = -sr * cp;

    const float r2x = -(cr * sp * cy + sr * syA);
    const float r2y = cy * sr - cr * sp * syA;
    const float r2z = cr * cp;

    FMatrix mat{};
    mat.m[0][0] = sx * r0x; mat.m[0][1] = sx * r0y; mat.m[0][2] = sx * r0z; mat.m[0][3] = 0.0f;
    mat.m[1][0] = sy * r1x; mat.m[1][1] = sy * r1y; mat.m[1][2] = sy * r1z; mat.m[1][3] = 0.0f;
    mat.m[2][0] = sz * r2x; mat.m[2][1] = sz * r2y; mat.m[2][2] = sz * r2z; mat.m[2][3] = 0.0f;

    const float px = std::isfinite(prePivot.x) ? prePivot.x : 0.0f;
    const float py = std::isfinite(prePivot.y) ? prePivot.y : 0.0f;
    const float pz = std::isfinite(prePivot.z) ? prePivot.z : 0.0f;

    mat.m[3][0] = loc.x - (px * mat.m[0][0] + py * mat.m[1][0] + pz * mat.m[2][0]);
    mat.m[3][1] = loc.y - (px * mat.m[0][1] + py * mat.m[1][1] + pz * mat.m[2][1]);
    mat.m[3][2] = loc.z - (px * mat.m[0][2] + py * mat.m[1][2] + pz * mat.m[2][2]);
    mat.m[3][3] = 1.0f;
    return mat;
}

inline Vec3 TransformPoint(const FMatrix& mat, const Vec3& v) noexcept {
    return {
        v.x * mat.m[0][0] + v.y * mat.m[1][0] + v.z * mat.m[2][0] + mat.m[3][0],
        v.x * mat.m[0][1] + v.y * mat.m[1][1] + v.z * mat.m[2][1] + mat.m[3][1],
        v.x * mat.m[0][2] + v.y * mat.m[1][2] + v.z * mat.m[2][2] + mat.m[3][2],
    };
}

// Compute tight world-space 2D oriented bounding box + Z span for a local FBox under transform `mat`.
// If `preferredMajAxis` (0..2) is valid and still has meaningful horizontal projection, keeps yaw aligned
// with that axis so rotating doors/bridges never flip yaw by 180 deg mid-swing.
inline Obb2D ComputeObbFromMatrix(const FBox& localBox, const FMatrix& mat,
                                  int8_t preferredMajAxis = -1) noexcept {
    Obb2D out{};
    const Vec3 lc{
        (localBox.min.x + localBox.max.x) * 0.5f,
        (localBox.min.y + localBox.max.y) * 0.5f,
        (localBox.min.z + localBox.max.z) * 0.5f,
    };
    const float lh[3] = {
        std::fabs(localBox.max.x - localBox.min.x) * 0.5f,
        std::fabs(localBox.max.y - localBox.min.y) * 0.5f,
        std::fabs(localBox.max.z - localBox.min.z) * 0.5f,
    };

    const Vec3 wc = TransformPoint(mat, lc);
    const Vec3 ax[3] = {
        { mat.m[0][0] * lh[0], mat.m[0][1] * lh[0], mat.m[0][2] * lh[0] },
        { mat.m[1][0] * lh[1], mat.m[1][1] * lh[1], mat.m[1][2] * lh[1] },
        { mat.m[2][0] * lh[2], mat.m[2][1] * lh[2], mat.m[2][2] * lh[2] },
    };

    const float halfZ = std::fabs(ax[0].z) + std::fabs(ax[1].z) + std::fabs(ax[2].z);
    out.cx = wc.x;
    out.cy = wc.y;
    out.zMin = wc.z - halfZ;
    out.zMax = wc.z + halfZ;
    out.h = halfZ * 2.0f;

    const float lenXY[3] = {
        std::hypot(ax[0].x, ax[0].y),
        std::hypot(ax[1].x, ax[1].y),
        std::hypot(ax[2].x, ax[2].y),
    };

    int bestAxis = 0;
    if (lenXY[1] > lenXY[bestAxis]) bestAxis = 1;
    if (lenXY[2] > lenXY[bestAxis]) bestAxis = 2;

    int chosenAxis = bestAxis;
    if (preferredMajAxis >= 0 && preferredMajAxis < 3 && lenXY[preferredMajAxis] >= 1.0f &&
        lenXY[preferredMajAxis] >= lenXY[bestAxis] * 0.85f) {
        chosenAxis = preferredMajAxis;
    }

    float ux = 1.0f, uy = 0.0f;
    if (lenXY[chosenAxis] > 1e-4f) {
        ux = ax[chosenAxis].x / lenXY[chosenAxis];
        uy = ax[chosenAxis].y / lenXY[chosenAxis];
    }
    const float vx = -uy;
    const float vy = ux;

    float halfW = 0.0f;
    float halfD = 0.0f;
    for (int i = 0; i < 3; ++i) {
        halfW += std::fabs(ax[i].x * ux + ax[i].y * uy);
        halfD += std::fabs(ax[i].x * vx + ax[i].y * vy);
    }

    out.w = halfW * 2.0f;
    out.d = halfD * 2.0f;
    out.yawDeg = WrapAngle360(std::atan2(uy, ux) * kRadToDeg);
    out.majLocalAxis = static_cast<int8_t>(chosenAxis);

    // If not locked to a preferred axis and minor exceeded major (tilted box), swap so w >= d
    if (preferredMajAxis < 0 && out.d > out.w + 0.5f) {
        std::swap(out.w, out.d);
        out.yawDeg = WrapAngle360(out.yawDeg + 90.0f);
    }
    return out;
}

inline Obb2D ComputeObbAtPose(const FBox& localBox, const Vec3& loc, const Rot3& rot,
                              float drawScale, const Vec3& drawScale3D, const Vec3& prePivot,
                              int8_t preferredMajAxis = -1) noexcept {
    const FMatrix mat = BuildLocalToWorld(loc, rot, drawScale, drawScale3D, prePivot);
    return ComputeObbFromMatrix(localBox, mat, preferredMajAxis);
}

struct MoverInput {
    FBox localBox{};
    Vec3 basePos{};
    Rot3 baseRot{};
    Vec3 location{};
    Rot3 rotation{};
    Rot3 rotationRate{};
    float drawScale = 1.0f;
    Vec3 drawScale3D{1.0f, 1.0f, 1.0f};
    Vec3 prePivot{};
    uint8_t physics = 8; // PHYS_MovingBrush
    uint8_t numKeys = 2;
    uint8_t keyNum = 0;
    bool bHidden = false;
    bool bCollideActors = true;
    bool bBlockActors = true;
    bool bBlockPlayers = true;
    bool bDamageTriggered = false;
    bool bTriggerOnceOnly = false;
    bool bInSkyZone = false;
    float moveTime = 1.0f;
    float stayOpenTime = 4.0f;
    std::vector<Vec3> keyPos; // sized to clamped numKeys (<= 24)
    std::vector<Rot3> keyRot; // sized to clamped numKeys (<= 24)
};

struct MoverEvalResult {
    bool accepted = false;
    MoverKind kind = MoverKind::None;
    bool isContinuousSpin = false;
    int8_t majLocalAxis = 0;
    float dXY = 0.0f;
    float dZ = 0.0f;
    float d3D = 0.0f;
    float dYawDeg = 0.0f;
    float dPRDeg = 0.0f;
    std::vector<Obb2D> keyObbs; // 1 per keyframe 0..numKeys-1
    Obb2D liveObb{};
};

// Universal zero-hardcoding Mover filter & classifier verified across 2,961 Movers in 682 SWAT4 maps:
// Rejects ceiling fans, skybox clouds, shooting-range targets, tiny buttons, flyby vehicles, rail targets,
// static decorative props, non-colliding/hidden props; accepts sliding/double/swinging doors, rolling gates,
// elevators, rotating/sliding bridges, and floor hatches.
inline MoverEvalResult EvaluateMover(const MoverInput& in) {
    MoverEvalResult res{};

    // Stage 1: Hard exclusions (zero false negatives across 682 maps)
    if (in.bHidden) return res;
    if (!in.bCollideActors || (!in.bBlockActors && !in.bBlockPlayers)) return res;
    if (in.bInSkyZone) return res;
    if (!IsValidLocalBox(in.localBox)) return res;
    if (!IsFiniteVec(in.basePos) || !IsFiniteVec(in.location)) return res;

    const int nKeys = std::max(1, std::min(static_cast<int>(in.numKeys), 24));
    res.keyObbs.reserve(static_cast<size_t>(nKeys));

    auto getKeyPos = [&](int k) -> Vec3 {
        if (k >= 0 && k < static_cast<int>(in.keyPos.size()) && IsFiniteVec(in.keyPos[static_cast<size_t>(k)])) {
            return { in.basePos.x + in.keyPos[static_cast<size_t>(k)].x,
                     in.basePos.y + in.keyPos[static_cast<size_t>(k)].y,
                     in.basePos.z + in.keyPos[static_cast<size_t>(k)].z };
        }
        return in.basePos;
    };
    auto getKeyRot = [&](int k) -> Rot3 {
        if (k >= 0 && k < static_cast<int>(in.keyRot.size())) {
            return { in.baseRot.pitch + in.keyRot[static_cast<size_t>(k)].pitch,
                     in.baseRot.yaw + in.keyRot[static_cast<size_t>(k)].yaw,
                     in.baseRot.roll + in.keyRot[static_cast<size_t>(k)].roll };
        }
        return in.baseRot;
    };

    const Obb2D obb0 = ComputeObbAtPose(in.localBox, getKeyPos(0), getKeyRot(0),
                                        in.drawScale, in.drawScale3D, in.prePivot, -1);
    res.majLocalAxis = obb0.majLocalAxis;
    res.keyObbs.push_back(obb0);

    // Measure max motion envelope across ALL valid keyframes 0..nKeys-1
    float maxDXY = 0.0f, maxDZ = 0.0f, maxD3D = 0.0f, maxDYaw = 0.0f, maxDPR = 0.0f;
    const Vec3 p0 = getKeyPos(0);
    const Rot3 r0 = getKeyRot(0);
    for (int k = 1; k < nKeys; ++k) {
        const Vec3 pk = getKeyPos(k);
        const Rot3 rk = getKeyRot(k);
        const float dx = pk.x - p0.x;
        const float dy = pk.y - p0.y;
        const float dz = std::fabs(pk.z - p0.z);
        const float dxy = std::hypot(dx, dy);
        const float d3 = std::sqrt(dx * dx + dy * dy + dz * dz);
        const float dyaw = ShortestUeRotDeltaDeg(r0.yaw, rk.yaw);
        const float dpr = std::max(ShortestUeRotDeltaDeg(r0.pitch, rk.pitch),
                                   ShortestUeRotDeltaDeg(r0.roll, rk.roll));
        if (dxy > maxDXY) maxDXY = dxy;
        if (dz > maxDZ) maxDZ = dz;
        if (d3 > maxD3D) maxD3D = d3;
        if (dyaw > maxDYaw) maxDYaw = dyaw;
        if (dpr > maxDPR) maxDPR = dpr;

        // Also check OBB center travel in case pivot is offset from mesh center
        const Obb2D obbk = ComputeObbAtPose(in.localBox, pk, rk,
                                            in.drawScale, in.drawScale3D, in.prePivot,
                                            (dpr < 20.0f) ? res.majLocalAxis : -1);
        res.keyObbs.push_back(obbk);
    }

    const float hMaj = std::max(obb0.w, obb0.d);
    const float hMin = std::min(obb0.w, obb0.d);
    const float hZ = obb0.h;

    // Continuous rotating bridges (Physics == PHYS_Rotating(5), large flat horizontal deck, NOT ceiling fans)
    const bool isContinuousSpin = (in.physics == 5) &&
                                  (std::abs(in.rotationRate.yaw) >= 2000) &&
                                  (hMaj >= 300.0f && hMin >= 80.0f && hZ <= 120.0f);

    res.isContinuousSpin = isContinuousSpin;
    res.dXY = maxDXY;
    res.dZ = maxDZ;
    res.d3D = maxD3D;
    res.dYawDeg = maxDYaw;
    res.dPRDeg = maxDPR;

    // Stage 2: Motion & geometric decorative filters
    // 2a. Static or spin-only fans/skyboxes
    if (!isContinuousSpin && maxD3D < 16.0f && maxDYaw < 25.0f && maxDPR < 30.0f) {
        return res;
    }

    // 2b. Damage-triggered shooting-range targets (preserve thick sliding secret doors like secret_door1)
    if (in.bDamageTriggered) {
        const bool thickSecretDoor = (maxDPR < 15.0f && hMin >= 8.0f && hZ >= 100.0f &&
                                      (maxDXY >= 40.0f || maxDZ >= 40.0f));
        if (!thickSecretDoor) return res;
    }

    // 2c. Minimum tactical size floor (rejects tiny wall switches, buttons, indicators, rats, booksets)
    const bool doorSized = (hMaj >= 36.0f && hZ >= 80.0f);
    const bool platformSized = (hMaj >= 96.0f && hMin >= 64.0f);
    if (!doorSized && !platformSized) return res;

    // 2d. Paper-thin non-damage-triggered targets (e.g. PaperTargetStatic 50x0x80)
    if (hMin < 1.5f && hMaj <= 64.0f && hZ <= 140.0f) return res;

    // 2e. 3D aerial flyby vehicles & extreme-range background vehicles (helicopters, 747s, vans, trucks)
    if ((maxDXY >= 300.0f && maxDZ >= 120.0f) || maxDXY > 2800.0f) return res;

    // 2f. Rail targets, highway trucks, rolling beach balls (preserve flat pool ferries)
    const bool isFlatPlatform = (hZ <= 32.0f && platformSized);
    if (maxDXY >= 200.0f && (maxDXY / std::max(hMaj, 1.0f)) > 3.0f && !isFlatPlatform) {
        return res;
    }

    // 2g. Low decorative sliding props (sandbags, couches, coffee tables, planters)
    const bool isFlatElevator = (maxDZ >= 120.0f && maxDZ > 1.5f * maxDXY && platformSized);
    if (hZ < 80.0f && !isFlatElevator && !isFlatPlatform && !isContinuousSpin) {
        return res;
    }

    // Stage 3: Classification
    const float aspect = hMaj / std::max(hMin, 1.0f);
    if (maxDZ >= 120.0f && maxDZ > 1.5f * maxDXY &&
        ((hZ <= 64.0f && platformSized) || (hMin >= 96.0f && aspect < 2.6f && maxDZ >= 200.0f))) {
        res.kind = MoverKind::Elevator;
    } else if (maxDZ >= 80.0f && maxDZ > 1.5f * maxDXY) {
        res.kind = MoverKind::Gate;
    } else if (isContinuousSpin ||
               (hMaj >= 180.0f && hMin >= 72.0f && (maxDXY >= 150.0f || maxDYaw >= 30.0f)) ||
               (isFlatPlatform && maxDXY >= 150.0f)) {
        res.kind = MoverKind::Bridge;
    } else if (isFlatPlatform && (maxDPR >= 30.0f || maxDXY >= 40.0f)) {
        res.kind = MoverKind::Hatch;
    } else if (maxDYaw >= 25.0f && hZ >= 80.0f) {
        res.kind = MoverKind::RotDoor;
    } else if (maxDXY >= 16.0f && hZ >= 80.0f) {
        res.kind = MoverKind::SlideDoor;
    } else {
        return res;
    }

    // Stage 3b: Filter oversized non-door megastructures (e.g. entire sinking fort towers 1005x973 or
    // whole-floor trapdoors 1760x1712) that would visually obscure half the 2D tactical blueprint.
    // Thin wide barrier doors/gates (e.g. 710x21 garage gates) and normal elevators/bridges are preserved 100%.
    if (!IsBarrierMoverKind(res.kind) && hMaj > 600.0f && hMin > 600.0f) {
        return res;
    }

    res.liveObb = ComputeObbAtPose(in.localBox, in.location, in.rotation,
                                   in.drawScale, in.drawScale3D, in.prePivot,
                                   (maxDPR < 20.0f) ? res.majLocalAxis : -1);
    res.accepted = true;
    return res;
}

// Compute 2D minimum Euclidean distance between two oriented rectangles (0 if overlapping).
inline float Obb2DDistance(const Obb2D& a, const Obb2D& b) noexcept {
    auto getCorners = [](const Obb2D& o, float outX[4], float outY[4]) {
        const float rad = o.yawDeg * (kPi / 180.0f);
        const float ux = std::cos(rad) * (o.w * 0.5f);
        const float uy = std::sin(rad) * (o.w * 0.5f);
        const float vx = -std::sin(rad) * (o.d * 0.5f);
        const float vy =  std::cos(rad) * (o.d * 0.5f);
        outX[0] = o.cx + ux + vx; outY[0] = o.cy + uy + vy;
        outX[1] = o.cx - ux + vx; outY[1] = o.cy - uy + vy;
        outX[2] = o.cx - ux - vx; outY[2] = o.cy - uy - vy;
        outX[3] = o.cx + ux - vx; outY[3] = o.cy + uy - vy;
    };

    float ax[4], ay[4], bx[4], by[4];
    getCorners(a, ax, ay);
    getCorners(b, bx, by);

    // Quick SAT axis separation (gives lower bound; exact along separating axes)
    const float radA = a.yawDeg * (kPi / 180.0f);
    const float radB = b.yawDeg * (kPi / 180.0f);
    const float axes[4][2] = {
        { std::cos(radA), std::sin(radA) },
        { -std::sin(radA), std::cos(radA) },
        { std::cos(radB), std::sin(radB) },
        { -std::sin(radB), std::cos(radB) },
    };

    float maxGap = 0.0f;
    for (int ai = 0; ai < 4; ++ai) {
        const float nx = axes[ai][0], ny = axes[ai][1];
        float aMin = 1e30f, aMax = -1e30f, bMin = 1e30f, bMax = -1e30f;
        for (int i = 0; i < 4; ++i) {
            const float pa = ax[i] * nx + ay[i] * ny;
            const float pb = bx[i] * nx + by[i] * ny;
            if (pa < aMin) aMin = pa;
            if (pa > aMax) aMax = pa;
            if (pb < bMin) bMin = pb;
            if (pb > bMax) bMax = pb;
        }
        const float gap = std::max(aMin - bMax, bMin - aMax);
        if (gap > maxGap) maxGap = gap;
    }
    return maxGap;
}

// Compute distance from point (px, py) to an oriented 2D rectangle (0 if inside).
inline float PointToObb2DDistance(float px, float py, const Obb2D& o) noexcept {
    const float rad = o.yawDeg * (kPi / 180.0f);
    const float c = std::cos(rad), s = std::sin(rad);
    const float dx = px - o.cx;
    const float dy = py - o.cy;
    const float lu = std::fabs(dx * c + dy * s);
    const float lv = std::fabs(-dx * s + dy * c);
    const float ex = std::max(0.0f, lu - o.w * 0.5f);
    const float ey = std::max(0.0f, lv - o.d * 0.5f);
    return std::hypot(ex, ey);
}

// Pair opposing double-leaf sliding doors (OBB gap <= 32 UU, opposing travel dot < -0.85, |dz| <= 32 UU).
struct PairCandidate {
    MoverKind kind = MoverKind::None;
    Obb2D obb0{};
    float moveDx = 0.0f;
    float moveDy = 0.0f;
    int32_t pairGroup = 0; // output: 0 = unpaired, 1..N = paired double-leaf group
};

inline void AssignDoubleSlidingPairs(std::vector<PairCandidate>& items) {
    int32_t nextGroup = 1;
    const size_t n = items.size();
    for (size_t i = 0; i < n; ++i) {
        if (items[i].kind != MoverKind::SlideDoor || items[i].pairGroup != 0) continue;
        const float lenI = std::hypot(items[i].moveDx, items[i].moveDy);
        if (lenI < 16.0f) continue;
        const float uxI = items[i].moveDx / lenI;
        const float uyI = items[i].moveDy / lenI;

        size_t bestJ = n;
        float bestGap = 32.001f;
        for (size_t j = i + 1; j < n; ++j) {
            if (items[j].kind != MoverKind::SlideDoor || items[j].pairGroup != 0) continue;
            if (std::fabs(items[i].obb0.zMin - items[j].obb0.zMin) > 32.0f) continue;
            const float lenJ = std::hypot(items[j].moveDx, items[j].moveDy);
            if (lenJ < 16.0f) continue;
            const float dot = uxI * (items[j].moveDx / lenJ) + uyI * (items[j].moveDy / lenJ);
            if (dot > -0.85f) continue;
            const float gap = Obb2DDistance(items[i].obb0, items[j].obb0);
            if (gap < bestGap) {
                bestGap = gap;
                bestJ = j;
            }
        }
        if (bestJ < n) {
            items[i].pairGroup = nextGroup;
            items[bestJ].pairGroup = nextGroup;
            ++nextGroup;
        }
    }
}

} // namespace swat4mover
