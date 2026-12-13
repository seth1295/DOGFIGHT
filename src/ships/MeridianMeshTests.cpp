#include "MeridianMesh.h"
#include <iostream>
#include <stdexcept>
#include <algorithm>
#include <cmath>
int main(int argc,char** argv) {
 if(argc!=2)return 2;
 try {
    const meridian::Mesh m=meridian::Load(argv[1]);
    if(m.vertices.size()<50000||m.parts.size()<100||m.HatchLids()!=16)
        throw std::runtime_error("MERIDIAN missing geometry or closed hatch components");
    float minX=1e6f,minY=1e6f,minZ=1e6f,maxX=-1e6f,maxY=-1e6f,maxZ=-1e6f;
    for(const auto& v:m.vertices){
        if(!std::isfinite(v.x)||!std::isfinite(v.y)||!std::isfinite(v.z)
           ||!std::isfinite(v.nx)||!std::isfinite(v.ny)||!std::isfinite(v.nz))
           throw std::runtime_error("Nonfinite ship vertex/normal");
        minX=std::min(minX,v.x);minY=std::min(minY,v.y);minZ=std::min(minZ,v.z);
        maxX=std::max(maxX,v.x);maxY=std::max(maxY,v.y);maxZ=std::max(maxZ,v.z);
    }
    const float length=maxZ-minZ,beam=maxX-minX,height=maxY-minY;
    if(length<200||length>240||beam<30||beam>36||height<40||height>60
       ||std::abs(m.referenceWaterline-11.f)>.1f)
       throw std::runtime_error("Ship dimensions or actual boot-topping waterline invalid");
    for(const auto& p:m.parts)
        if(p.first+p.count>m.vertices.size()||p.count%3)
            throw std::runtime_error("Part range damaged");

    ocean::Waves ocean;
    ocean.Generate(12.f,3.6f,1.f);
    meridian::FloatState ship;
    const double startX=ship.x,startZ=ship.z;
    for(int i=0;i<120*60;++i){
        ship.Step(ocean,double(i)/120.,1./120.,.85f);
        if(!std::isfinite(ship.heave)||!std::isfinite(ship.pitch)||!std::isfinite(ship.roll)
           ||std::abs(ship.heave)>10.0||std::abs(ship.roll)>.12||std::abs(ship.pitch)>.10)
           throw std::runtime_error("Vessel heave/attitude diverged");
    }
    // 12 knots over 60 seconds: verify actual directional translation, not
    // just wave animation at an otherwise fixed world position.
    const double expectedDistance=ship.speedKnots*(1852.0/3600.0)*60.0;
    if(std::abs(ship.distanceTravelledM-expectedDistance)>0.01 ||
       std::abs(ship.x-startX-std::sin(ship.headingRad)*expectedDistance)>0.01 ||
       std::abs(ship.z-startZ-std::cos(ship.headingRad)*expectedDistance)>0.01)
       throw std::runtime_error("MERIDIAN directional travel incorrect");
    meridian::FloatState eastbound;
    eastbound.headingRad=1.5707963267948966;
    const double eastX=eastbound.x,eastZ=eastbound.z;
    for(int i=0;i<120;++i)
        eastbound.Step(ocean,double(i)/120.,1.0/120.,.85f);
    if(std::abs(eastbound.x-eastX-12.0*(1852.0/3600.0))>0.01 ||
       std::abs(eastbound.z-eastZ)>0.01)
       throw std::runtime_error("MERIDIAN world heading/travel axis incorrect");
    meridian::FloatState anchored;
    anchored.speedKnots=0.0;
    anchored.Step(ocean,0.0,1.0/60.0,.85f);
    if(anchored.x!=330.0 || anchored.z!=280.0)
       throw std::runtime_error("Zero-speed vessel drifted");
    std::cout<<"MERIDIAN: "<<m.parts.size()<<" independent parts, "
             <<m.HatchLids()<<" lids, "<<m.vertices.size()<<" vertices, "
             <<"hull L="<<length<<" m B="<<beam<<" m H="<<height<<" m "
             <<"waterline="<<m.referenceWaterline<<" m, "
             <<"travel="<<ship.distanceTravelledM<<" m at "<<ship.speedKnots<<" kn, "
             <<"ocean-sampled heave="<<ship.heave<<" m, "
             <<"roll="<<ship.roll<<" rad, pitch="<<ship.pitch<<" rad: PASS\n";
    return 0;
 }catch(const std::exception& e){std::cerr<<"MERIDIAN TEST FAILED: "<<e.what()<<"\n";return 1;}
}
