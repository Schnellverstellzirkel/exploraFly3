#pragma once
#include "renderer.hpp"
#include "flight.hpp"
#include "png.hpp"
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>

using namespace fly;
namespace {
struct Pose {
    const char *tag;
    V3 target;
    double azimuth, elevation, range, fov, sunYaw, sunPitch, bank;
    bool cockpit;
};
const Pose studies[]={
    {"gauges",{},0,-36,0,38,25,37,26,true},
    {"inside",{},0,-8,0,65,58,22,12,true},
    {"right",{},53,-42,0,53,308,68,-10,true},
    {"deck",{},0,-26,0,45,285,58,0,true},
    {"pilot",{-.15,-.02,1.32},115,-9,2.4,28,25,37,0,false},
    {"port",wyvern::portCamera,90,8,0,60.44,25,37,0,false},
    {"pipe",{-.77,-.88,-.11},58,-8,3.6,21,218,14,0,false},
    {"fin",wyvern::finCamera,0,-12,0,60.44,155,25,-20,false}
};
Scene setup(const Pose &pose) {
    Point origin{-4400,9230,pose.cockpit?2000.:950.};
    auto frame=launch(origin,rad(116),rad(-3),rad(pose.bank));
    frame.rotorPhase=rad(13.);
    Scene scene;
    scene.aircraft=airView(frame,pose.cockpit);
    scene.light.sun=orientation(rad(pose.sunYaw),rad(pose.sunPitch)).forward;
    scene.density=160;
    auto look=frame.pose*attitude(rad(pose.azimuth),rad(pose.elevation));
    scene.camera=cockpitCamera(frame,rad(pose.fov));
    scene.camera.axes=look.axes();
    if(!pose.cockpit)scene.camera.eye=origin+frame.pose*pose.target-scene.camera.axes.forward*pose.range;
    return scene;
}
} // namespace
