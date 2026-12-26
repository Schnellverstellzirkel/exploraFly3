#pragma once
#include "flight.hpp"
#include <array>
#include <cstdint>

namespace fly::contact {
// Compact shell from the aircraft lofts. Faces use local indices within
// a piece. Independent pieces can be culled or hinged as a whole.
enum class Part : uint8_t { fuselage, canopy, propeller, wing, stabilizer, fin, finlet };

struct Vertex {
    float x, y, z;

    V3 position() const { return {x, y, z}; }
};

struct Face {
    uint8_t a, b, c;
};

struct Piece {
    uint16_t vertexStart, faceStart, faces;
    uint8_t count, joint;
    Part part;
    bool blend{};
    V3 centre, extent;
    double radius, reach; // from aircraft origin and hinge line, metres
    double sweepRadius{}; // distance to wing pivot in the horizontal plane
};

struct Hull {
    static constexpr int pieceLimit = 192;
    static constexpr double radius = 8.;
    std::array<Vertex, 1664> vertices;
    std::array<Face, 3104> faces;
    std::array<Piece, 32> pieces;
    int vertexCount{}, faceCount{}, pieceCount{};
    V3 centre, extent; // local box enclosing all possible control angles

    Hull();
};

struct Hinge {
    V3 pivot, axis;
    int joint{};

    explicit Hinge(int id);
    double angle(const Pilot &p) const;

    V3 apply(V3 point, double a) const {
        return a == 0. ? point : pivot + spin(axis * a) * (point - pivot);
    }
};

const Hull &shell();
} // namespace fly::contact
