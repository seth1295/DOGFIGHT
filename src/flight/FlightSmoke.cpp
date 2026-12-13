#include "FlightDynamics.h"
#include <cmath>
#include <iostream>
#include <stdexcept>
int main(int argc,char** argv) {
    if(argc!=2) {std::cerr<<"Expected JSBSim asset root\n";return 2;}
    try {
        for(int aircraft=0;aircraft<2;++aircraft) {
            dogflight::Dynamics f;
            f.Reset(argv[1],aircraft);
            auto initial=f.state();
            if(std::abs(initial.altitudeM-1524.0)>2) throw std::runtime_error("Unexpected starting altitude");
            dogflight::Controls c;
            c.leftThrottle=0.8;c.rightThrottle=aircraft==0?0.7:0.8;
            for(int i=0;i<240;++i) f.Advance(1.0/120.0,c);
            auto state=f.state();
            if(!std::isfinite(state.altitudeM)||!std::isfinite(state.airspeedKts))
                throw std::runtime_error("Nonfinite state after stepping");
            std::cout<<(aircraft==0?"Blue":"Red")<<": initial altitude "<<initial.altitudeM
                <<"m; after 2s "<<state.altitudeM<<"m; speed "<<state.airspeedKts
                <<" kts; Mach "<<state.mach<<"\n";
        }
        return 0;
    }catch(const std::exception& e){std::cerr<<"FAILED: "<<e.what()<<"\n";return 1;}
}
