#include "FGFDMExec.h"
#include "initialization/FGInitialCondition.h"
#include "models/FGPropulsion.h"
#include "simgear/misc/sg_path.hxx"
#include <iostream>
#include <iomanip>
#include <cmath>
#include <algorithm>
#include <stdexcept>
int main(int argc,char**argv){
 if(argc!=2)return 2;
 try{
  for(const char* plane:{"blue","red"})
  for(double airspeed:{150.,250.,350.})
  for(double throttle:{0.25,0.70,1.0})
  for(double stick:{0.,1.}){
   JSBSim::FGFDMExec f;
   f.SetRootDir(SGPath(argv[1]));f.SetAircraftPath(SGPath("aircraft"));
   f.SetEnginePath(SGPath("engine"));f.SetSystemsPath(SGPath("systems"));
   f.Setdt(1./120.);
   if(!f.LoadModel(plane))throw std::runtime_error("load");
   auto ic=f.GetIC();ic->SetLatitudeDegIC(0);ic->SetLongitudeDegIC(0);
   ic->SetAltitudeASLFtIC(5000);ic->SetVtrueKtsIC(airspeed);
   ic->SetPhiDegIC(0);ic->SetThetaDegIC(0);ic->SetPsiDegIC(0);ic->SetAlphaDegIC(2);
   if(!f.RunIC())throw std::runtime_error("IC");
   f.GetPropulsion()->InitRunning(-1);
   auto p=[&](const char* s){return f.GetPropertyValue(s);};
   double minG=1e9,maxAOA=0,maxQ=0,thr2=0,thr8=0,speed2=0,speed8=0,q8=0;
   for(int i=0;i<=960;i++){
    double t=i/120.;
    f.SetPropertyValue("fcs/elevator-cmd-norm",stick);
    f.SetPropertyValue("fcs/throttle-cmd-norm[0]",throttle);
    if(std::string(plane)=="blue")f.SetPropertyValue("fcs/throttle-cmd-norm[1]",throttle);
    if(i>0&&!f.Run())throw std::runtime_error("Run");
    minG=std::min(minG,p("accelerations/n-pilot-z-norm"));
    maxAOA=std::max(maxAOA,std::abs(p("aero/alpha-deg")));
    maxQ=std::max(maxQ,std::abs(p("velocities/q-rad_sec")));
    if(i==240){speed2=p("velocities/vtrue-kts");thr2=p("propulsion/engine[0]/thrust-lbs");}
    if(i==960){speed8=p("velocities/vtrue-kts");thr8=p("propulsion/engine[0]/thrust-lbs");q8=p("velocities/q-rad_sec");}
   }
   std::cout<<std::fixed<<std::setprecision(2)
     <<"PERF plane="<<plane<<" init="<<airspeed<<" throttle="<<throttle<<" stick="<<stick
     <<" speed2="<<speed2<<" speed8="<<speed8
     <<" thrust2="<<thr2<<" thrust8="<<thr8
     <<" maxPullG="<<(-minG)<<" maxAOA="<<maxAOA<<" maxQ="<<maxQ<<" q8="<<q8<<"\n";
  }
 }catch(const std::exception&e){std::cerr<<"ERR "<<e.what()<<"\n";return 1;}
}
