#include "FlightDynamics.h"
#include "ThrottleDetent.h"
#include <limits>
#include <cmath>
#include <iostream>
#include <stdexcept>
int main(int argc,char** argv) {
 if(argc!=2) return 2;
 try {
  // An unmodified 0..1 cockpit/HOTAS lever controls dry thrust and reheat.
  const auto near=[](double a,double b){return std::abs(a-b)<1e-9;};
  if(!near(dogflight::TurbineThrottleFromLever(0.0),0.0) ||
     !near(dogflight::TurbineThrottleFromLever(dogflight::kAfterburnerDetent),1.0) ||
     !near(dogflight::TurbineThrottleFromLever(1.0),2.0) ||
     !near(dogflight::AfterburnerFromLever(dogflight::kAfterburnerDetent),0.0) ||
     !near(dogflight::AfterburnerFromLever(1.0),1.0) ||
     !near(dogflight::TurbineThrottleFromLever(1.3),2.0) ||
     !near(dogflight::TurbineThrottleFromLever(-0.4),0.0) ||
     !near(dogflight::TurbineThrottleFromLever(std::numeric_limits<double>::quiet_NaN()),0.0))
     throw std::runtime_error("Afterburner detent mapping invalid");
  for(int aircraft=0;aircraft<2;++aircraft) {
    auto accelerate=[&](double lever){
      dogflight::Dynamics flight;flight.Reset(argv[1],aircraft);
      dogflight::Controls controls;controls.leftThrottle=lever;controls.rightThrottle=lever;
      for(int i=0;i<120*8;++i)flight.Advance(1.0/120.0,controls);
      return flight.state().airspeedKts;
    };
    const double dry=accelerate(dogflight::kAfterburnerDetent);
    const double wet=accelerate(1.0);
    std::cout<<(aircraft==0?"BLUE":"RED")<<"  8s military TAS="<<dry
             <<"kt  8s full reheat TAS="<<wet<<"kt\n";
    if(!(wet>dry+6.0))
       throw std::runtime_error("Full throttle travel fails to produce greater afterburner acceleration");
  }
  for(int aircraft=0;aircraft<2;++aircraft) {
   auto run=[&](double cmd){
    dogflight::Dynamics flight;flight.Reset(argv[1],aircraft);
    if(std::abs(flight.state().altitudeM-1524.0)>2.0)throw std::runtime_error("Spawn altitude wrong");
    if(flight.state().airspeedKts<200.0)throw std::runtime_error("Spawn has no flying airspeed");
    dogflight::Controls c;c.pitch=cmd;c.leftThrottle=0.7;c.rightThrottle=0.7;
    for(int i=0;i<120;++i)flight.Advance(1.0/120.0,c);
    return flight.state().pitchRad;
   };
   const double fwd=run(-0.4),neutral=run(0),aft=run(0.4);
   std::cout<<(aircraft==0?"BLUE":"RED")<<"  W/nose-down="<<fwd
      <<"  neutral="<<neutral<<"  S/nose-up="<<aft<<" radians after 1s\n";
   if(!(aft>neutral+0.015 && fwd<neutral-0.015))throw std::runtime_error("Pitch controls reversed or ineffective");
   if(std::abs(neutral)>0.20)throw std::runtime_error("Large neutral pitch divergence");
  }
  return 0;
 }catch(const std::exception& e){std::cerr<<"HANDLING TEST FAILED: "<<e.what()<<"\n";return 1;}
}