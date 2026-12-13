#include "MeridianOrbitCamera.h"
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>

static void Verify(bool result,const char* message){
    if(!result)throw std::runtime_error(message);
}
static bool Near(double a,double b,double tolerance=1e-7){
    return std::abs(a-b)<=tolerance;
}
int main(){
    try {
        using meridian::FloatState;
        using meridian::OrbitCamera;
        FloatState ship;
        OrbitCamera camera;
        auto initial=camera.Calculate(ship);
        const auto radial=[&](const OrbitCamera::Pose& p){
            return std::hypot(p.x-p.focusX,std::hypot(p.y-p.focusY,p.z-p.focusZ));
        };
        Verify(Near(radial(initial),camera.distance),"Initial orbit radius incorrect");
        Verify(Near(initial.focusX,ship.x)&&Near(initial.focusZ,ship.z),
               "Initial target not at vessel centre");

        camera.Orbit(180.0,-60.0);
        auto rotated=camera.Calculate(ship);
        Verify(!Near(initial.x,rotated.x)||!Near(initial.z,rotated.z),
               "RMB horizontal drag did not orbit");
        Verify(!Near(initial.y-initial.focusY,rotated.y-rotated.focusY),
               "RMB vertical drag did not change elevation");
        Verify(Near(radial(rotated),camera.distance),"Orbit changed radius");

        const double beforeZoom=camera.distance;
        camera.Zoom(3.0);
        Verify(camera.distance<beforeZoom,"Wheel-up should zoom in");
        camera.Zoom(-3.0);
        Verify(Near(camera.distance,beforeZoom),"Opposite wheel inputs should cancel");
        camera.Zoom(10000.0);
        for(int i=0;i<20;i++)camera.Zoom(10000.0);
        Verify(Near(camera.distance,OrbitCamera::MinDistance),"Minimum zoom clamp failed");
        for(int i=0;i<30;i++)camera.Zoom(-10000.0);
        Verify(Near(camera.distance,OrbitCamera::MaxDistance),"Maximum zoom clamp failed");

        camera.Reset();
        camera.Pan(120.0,65.0);
        auto panned=camera.Calculate(ship);
        Verify(!Near(initial.focusX,panned.focusX)||!Near(initial.focusY,panned.focusY)||
               !Near(initial.focusZ,panned.focusZ),"MMB drag did not pan focus");
        Verify(Near(radial(panned),camera.distance),"Panning affected camera radius");

        // Follow both translation and heading, preserving the local pan offset.
        FloatState moved=ship;
        moved.x+=350.0;moved.z+=110.0;moved.heave+=3.0;
        auto translated=camera.Calculate(moved);
        Verify(Near(translated.x-panned.x,350.0) &&
               Near(translated.z-panned.z,110.0) &&
               Near(translated.y-panned.y,3.0),"Boat camera failed to follow translation");
        moved.headingRad+=0.9;
        auto turned=camera.Calculate(moved);
        Verify(Near(radial(turned),camera.distance),"Heading change broke orbit");
        Verify(Near(std::hypot(turned.focusX-moved.x,turned.focusZ-moved.z),
                    std::hypot(panned.focusX-ship.x,panned.focusZ-ship.z)),
               "Panned target did not rotate with ship heading");

        camera.Reset();
        auto reset=camera.Calculate(ship);
        Verify(Near(reset.x,initial.x)&&Near(reset.y,initial.y)&&Near(reset.z,initial.z),
               "Home reset did not restore default view");
        camera.Orbit(0.0,-100000.0);
        Verify(Near(camera.pitch,-0.25),"Lower pitch clamp failed");
        camera.Orbit(0.0,100000.0);
        Verify(Near(camera.pitch,1.42),"Upper pitch clamp failed");

        std::cout<<"MERIDIAN orbit camera: RMB orbit, wheel zoom, MMB pan, "
                    "ship-follow, heading-follow, Home reset and bounds: PASS\n";
        return 0;
    }catch(const std::exception& e){
        std::cerr<<"MERIDIAN orbit camera FAILED: "<<e.what()<<"\n";
        return 1;
    }
}
