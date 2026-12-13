#pragma once
// MERIDIAN asset format: closed-hatch Blender mesh, independent object ranges.
// Blender Z is UP; exported ship is Y-up, with original Blender X along +Z.
#include <array>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>
#include <cmath>
#include <algorithm>
#include "ocean/OceanCPU.h"

namespace meridian {
struct Vertex {
    float x,y,z,nx,ny,nz,r,g,b;
};
static_assert(sizeof(Vertex)==36);
struct Part {
    std::string name;
    uint32_t first=0, count=0;
};
struct Mesh {
    std::vector<Vertex> vertices;
    std::vector<Part> parts;
    float referenceWaterline=8.2f;
    size_t HatchLids() const {
        return size_t(std::count_if(parts.begin(),parts.end(),[](const Part& p) {
            return p.name.rfind("HATCH_LID_",0)==0;
        }));
    }
};
inline Mesh Load(const std::filesystem::path& file) {
    std::ifstream input(file,std::ios::binary);
    if(!input)throw std::runtime_error("Missing MERIDIAN ship asset: "+file.string());
    std::array<char,8> magic{};
    input.read(magic.data(),8);
    if(std::memcmp(magic.data(),"MERID001",8)!=0)
        throw std::runtime_error("Invalid MERIDIAN asset magic");
    uint32_t countParts=0,countVertices=0;
    float waterline=0;
    input.read(reinterpret_cast<char*>(&countParts),4);
    input.read(reinterpret_cast<char*>(&countVertices),4);
    input.read(reinterpret_cast<char*>(&waterline),4);
    if(countParts==0||countParts>2000||countVertices<100||countVertices>2000000
       ||!std::isfinite(waterline)||waterline<0||waterline>30)
        throw std::runtime_error("Invalid MERIDIAN asset counts/waterline");
    const uint64_t expectedSize=20ULL+uint64_t(countVertices)*sizeof(Vertex)
                                  +uint64_t(countParts)*104ULL;
    input.seekg(0,std::ios::end);
    if(uint64_t(input.tellg())!=expectedSize)
        throw std::runtime_error("MERIDIAN geometry/parts file truncated or malformed");
    input.seekg(20,std::ios::beg);
    Mesh result;
    result.referenceWaterline=waterline;
    result.vertices.resize(countVertices);
    input.read(reinterpret_cast<char*>(result.vertices.data()),
               std::streamsize(countVertices)*sizeof(Vertex));
    for(uint32_t i=0;i<countParts;++i){
        std::array<char,96> name{};
        uint32_t first=0,count=0;
        input.read(name.data(),name.size());
        input.read(reinterpret_cast<char*>(&first),4);
        input.read(reinterpret_cast<char*>(&count),4);
        if(count==0||count%3||first>countVertices||count>countVertices-first)
           throw std::runtime_error("MERIDIAN part has invalid triangle range");
        result.parts.push_back({std::string(name.data(),strnlen(name.data(),95)),first,count});
    }
    if(!input||result.HatchLids()!=16)
        throw std::runtime_error("MERIDIAN hatch lids missing from closed-ship asset");
    return result;
}

// First-stage floating-body trial: hydrostatic response to the exact water
// surface used by the GPU ocean. It is deliberately not yet a 6-DOF vessel
// dynamics or flooded-compartment simulator.
struct FloatState {
    double x=330, z=280, headingRad=0.15;
    // Constant-speed travel along the ship's +Z bow direction; negative = astern.
    // No steering or propulsion simulation yet. Wake effects: MeridianWake.h.
    double speedKnots=12.0, distanceTravelledM=0.0;
    double heave=0, heaveRate=0, pitch=0, pitchRate=0, roll=0, rollRate=0;
    double restHeight=0;
    bool initialized=false;
    void Step(const ocean::Waves& waves,double time,double dt,float choppiness) {
        if(!std::isfinite(dt)||dt<=0.0)return;
        // Keep motion frame-rate independent, while limiting huge movement after a pause.
        const double travelDt=std::min(dt,0.25);
        const double knots=std::isfinite(speedKnots)?speedKnots:0.0;
        const double distance=knots*(1852.0/3600.0)*travelDt;
        x+=std::sin(headingRad)*distance;
        z+=std::cos(headingRad)*distance;
        distanceTravelledM+=std::abs(distance);
        dt=std::min(travelDt,1.0/20.0);
        const double halfLength=98.0, halfBeam=12.2;
        auto water=[&](double lx,double lz){
            const double c=std::cos(headingRad),s=std::sin(headingRad);
            const double wx=x+lx*c+lz*s, wz=z-lx*s+lz*c;
            return double(waves.Height(wx,wz,time,choppiness));
        };
        // Nine physically distributed hull-section samples; centre receives
        // additional weighting so short local waves do not toss a 219 m ship.
        const double bow=water(0,halfLength),stern=water(0,-halfLength);
        const double port=water(-halfBeam,0),starboard=water(halfBeam,0);
        const double centre=water(0,0);
        const double quarter1=water(0,-halfLength*.5);
        const double quarter2=water(0,halfLength*.5);
        const double bport=water(-halfBeam,halfLength*.5);
        const double bstar=water(halfBeam,halfLength*.5);
        const double targetHeave=(3*centre+bow+stern+port+starboard+
                                  quarter1+quarter2+bport+bstar)/11.0;
        const double targetPitch=std::clamp(std::atan2(bow-stern,2*halfLength)*.75,-.08,.08);
        const double targetRoll=std::clamp(std::atan2(port-starboard,2*halfBeam)*.55,-.11,.11);
        if(!initialized){
            initialized=true;heave=targetHeave;pitch=targetPitch;roll=targetRoll;
        }
        auto spring=[dt](double& v,double& speed,double target,double omega){
            // Overdamped to prevent 200 m vessel resonating at wave frequency.
            const double accel=omega*omega*(target-v)-2.0*omega*speed;
            speed+=accel*dt;v+=speed*dt;
        };
        spring(heave,heaveRate,targetHeave,1.0);
        spring(pitch,pitchRate,targetPitch,.65);
        spring(roll,rollRate,targetRoll,.85);
    }
};
}
