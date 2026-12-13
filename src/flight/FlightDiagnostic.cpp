#include "FGFDMExec.h"
#include "initialization/FGInitialCondition.h"
#include "models/FGPropulsion.h"
#include "simgear/misc/sg_path.hxx"
#include <iostream>
#include <iomanip>
#include <cmath>
#include <string>
int main(int argc,char** argv) {
  if(argc<2) return 2;
  std::cout<<std::fixed<<std::setprecision(3);
  for(const char* plane:{"blue","red"}) {
    for(const double speed:{0.0,240.0}) {
      for(const double cmd:{-0.5,0.0,0.5}) {
        JSBSim::FGFDMExec fd;
        fd.SetRootDir(SGPath(argv[1]));
        fd.SetAircraftPath(SGPath("aircraft"));
        fd.SetEnginePath(SGPath("engine"));
        fd.SetSystemsPath(SGPath("systems"));
        fd.Setdt(1.0/120);
        if(!fd.LoadModel(plane))return 3;
        auto ic=fd.GetIC();
        ic->SetLatitudeDegIC(0);
        ic->SetLongitudeDegIC(0);
        ic->SetAltitudeASLFtIC(5000);
        ic->SetVtrueKtsIC(speed);
        ic->SetPhiDegIC(0);
        ic->SetThetaDegIC(speed>0?2.0:0.0);
        if(speed>0)ic->SetAlphaDegIC(2.0);
        ic->SetPsiDegIC(0);
        if(!fd.RunIC())return 4;
        fd.GetPropulsion()->InitRunning(-1);
        const auto prop=[&](const char* s){return fd.GetPropertyValue(s);};
        for(int i=0;i<=600;++i) {
          if(i==0||i==60||i==120||i==360||i==600) {
            std::cout<<"RESULT plane="<<plane<<" airspeed_init="<<speed<<" cmd="<<cmd<<" time="<<double(i)/120
            <<" alt_ft="<<prop("position/h-sl-ft")
            <<" theta_deg="<<prop("attitude/theta-deg")
            <<" aoa_deg="<<prop("aero/alpha-deg")
            <<" vtrue_kts="<<prop("velocities/vtrue-kts")
            <<" q_radsec="<<prop("velocities/q-rad_sec")
            <<" elev_rad="<<prop("fcs/elevator-pos-rad")
            <<" n_g="<<prop("accelerations/n-pilot-z-norm")
            <<"\n";
          }
          if(i==600)break;
          fd.SetPropertyValue("fcs/elevator-cmd-norm",cmd);
          fd.SetPropertyValue("fcs/throttle-cmd-norm[0]",0.75);
          if(std::string(plane)=="blue")fd.SetPropertyValue("fcs/throttle-cmd-norm[1]",0.75);
          if(!fd.Run())return 5;
        }
      }
    }
  }
}
