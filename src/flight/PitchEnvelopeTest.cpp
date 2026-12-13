#include "FGFDMExec.h"
#include "initialization/FGInitialCondition.h"
#include "models/FGPropulsion.h"
#include "simgear/misc/sg_path.hxx"
#include <iostream>
#include <iomanip>
#include <algorithm>
#include <cmath>
#include <string>
#include <stdexcept>
int main(int argc,char** argv) {
 if(argc!=2)return 2;
 try {
  for(const char* plane:{"blue","red"}) for(double v:{100.,150.,250.,350.,500.,650.}) for(const char* mode:{"neutral","pulse","half","full","forward"}) {
   JSBSim::FGFDMExec sim;
   sim.SetRootDir(SGPath(argv[1]));sim.SetAircraftPath(SGPath("aircraft"));
   sim.SetEnginePath(SGPath("engine"));sim.SetSystemsPath(SGPath("systems"));
   sim.Setdt(1./120.);
   if(!sim.LoadModel(plane))return 3;
   auto ic=sim.GetIC();ic->SetLatitudeDegIC(0);ic->SetLongitudeDegIC(0);
   ic->SetAltitudeASLFtIC(5000);ic->SetVtrueKtsIC(v);
   ic->SetThetaDegIC(2);ic->SetPhiDegIC(0);ic->SetPsiDegIC(0);ic->SetAlphaDegIC(2);
   if(!sim.RunIC())return 4;
   sim.GetPropulsion()->InitRunning(-1);
   auto p=[&](const char* name){return sim.GetPropertyValue(name);};
   double minpitch=1e5,maxpitch=-1e5,maxq=0,maxalpha=0,maxg=-1e5,minG=1e5;
   double p1=0,p2=0,p4=0,p6=0,v6=0,alpha6=0,el1=0,el4=0;
   for(int i=0;i<=720;i++){
    double t=i/120.;
    double cmd=0;
    if(std::string(mode)=="pulse")cmd=t<0.7?0.60:0;
    if(std::string(mode)=="half")cmd=t<3?0.5:0;
    if(std::string(mode)=="full")cmd=t<4?1:0;
    if(std::string(mode)=="forward")cmd=t<3?-1:0;
    sim.SetPropertyValue("fcs/elevator-cmd-norm",cmd);
    sim.SetPropertyValue("fcs/throttle-cmd-norm[0]",0.70);
    if(std::string(plane)=="blue")sim.SetPropertyValue("fcs/throttle-cmd-norm[1]",0.70);
    if(i>0&&!sim.Run())return 5;
    double theta=p("attitude/theta-deg"),q=p("velocities/q-rad_sec"),alpha=p("aero/alpha-deg");
    minpitch=std::min(minpitch,theta);maxpitch=std::max(maxpitch,theta);
    maxq=std::max(maxq,std::abs(q));maxalpha=std::max(maxalpha,std::abs(alpha));
    maxg=std::max(maxg,p("accelerations/n-pilot-z-norm"));
    minG=std::min(minG,p("accelerations/n-pilot-z-norm"));
    if(i==120){p1=theta;el1=p("fcs/elevator-pos-rad");}
    if(i==240)p2=theta;
    if(i==480){p4=theta;el4=p("fcs/elevator-pos-rad");}
    if(i==720){p6=theta;v6=p("velocities/vtrue-kts");alpha6=alpha;}
   }
   const std::string scenario(mode);
   // Flight-control regression: measured response, not a prescribed angle/attitude hold.
   // The low-speed cases must retain real loss of aerodynamic authority.
   if(v>=250.0 && v<=350.0 && scenario=="full" &&
      (maxq>0.50 || maxalpha>12.0 || p2<p1+5.0 || p4<p2+8.0))
      throw std::runtime_error(std::string("Pitch authority/damping regression: ")+plane+" "+mode);
   if(v>=250.0 && v<=350.0 && scenario=="pulse" &&
      (maxq>0.35 || maxalpha>10.0 || p1<2.0))
      throw std::runtime_error(std::string("Pitch pulse regression: ")+plane+" "+mode);
   if(v<=150.0 && scenario=="full" && (maxq>0.25 || maxalpha>20.0))
      throw std::runtime_error(std::string("Low-speed pitch response regression: ")+plane+" "+mode);
   std::cout<<std::fixed<<std::setprecision(2)<<"TEST plane="<<plane<<" speed="<<v<<" mode="<<mode
     <<" p1="<<p1<<" p2="<<p2<<" p4="<<p4<<" p6="<<p6
     <<" minP="<<minpitch<<" maxP="<<maxpitch<<" maxQ="<<maxq
     <<" maxAoA="<<maxalpha<<" maxG="<<maxg<<" minG="<<minG
     <<" v6="<<v6<<" a6="<<alpha6<<" elev1="<<el1<<" elev4="<<el4<<"\n";
  }
 }catch(const std::exception& e){std::cerr<<"ERR "<<e.what()<<"\n";return 10;}
 return 0;
}
