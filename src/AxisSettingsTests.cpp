#include "MenuModel.h"
#include <iostream>
#include <stdexcept>
#include <chrono>
using namespace dogui;
void check(bool v){if(!v)throw std::runtime_error("axis test failed");}
bool near(float a,float b){return std::abs(a-b)<.0001f;}
void click(Model& m,Snapshot& s,int id){m.layout(s);for(auto h:m.hits)if(h.id==id){m.click(h.r.x+h.r.w*.5f,h.r.y+h.r.h*.5f,s);return;}throw std::runtime_error("missing hit");}
int main(){
 AxisSettings a;for(int i=0;i<=1000;++i)check(near(a.process(i*.001f),i*.001f));
 a.minimum=.1f;a.center=.4f;a.maximum=.9f;check(near(a.process(.1f),0)&&near(a.process(.4f),.5)&&near(a.process(.9f),1));
 a.deadzone=10;a.endpoint=10;check(near(a.process(.42f),.5)&&near(a.process(.87f),1));
 a.curve=200;check(a.process(.65f)<.75f);a.invert=true;check(a.process(.65f)<.5f);a.invert=false;
 a=AxisSettings{};a.unipolar=true;a.deadzone=10;a.endpoint=10;check(near(a.process(.05f),0)&&near(a.process(.95f),1));
 for(int inv=0;inv<2;++inv){a.invert=inv;float last=a.process(0);for(int i=1;i<=1000;++i){float v=a.process(i*.001f);check(v>=0&&v<=1&&(inv?v<=last+1e-6f:v>=last-1e-6f));last=v;}}
 // HOTAS flight-control axes must be discoverable without paging, assignable,
 // independently mapped, invertible, and persisted to settings.
 {
  Model flight;Snapshot fs;Device stick;stick.id="flightstick";stick.name=L"X56 H.O.T.A.S. Stick (HID)";
  stick.axes={.5f,.5f,.5f,.5f,.5f,.5f,.5f,.5f};fs.devices.push_back(stick);
  flight.selected=stick.id;flight.go(Page::Controls);click(flight,fs,36);
  check(std::wstring(names[PitchAxis])==L"Pitch (elevator)");
  check(std::wstring(names[RollAxis])==L"Roll (ailerons)");
  check(std::wstring(names[YawAxis])==L"Yaw (rudder)");
  flight.layout(fs);
  for(Action a:{PitchAxis,RollAxis,YawAxis,ThrottleAxis,LeftAxis,RightAxis,LookX,LookY}){
   bool found=false;
   for(const auto& hit:flight.hits)if(hit.id==100+a)found=true;
   check(found);
   bool label=false;
   for(const auto& draw:flight.draws)if(draw.text==names[a])label=true;
   check(label);
  }
  for(const auto& draw:flight.draws)
   check(draw.r.x>=0 && draw.r.y>=0 && draw.r.x+draw.r.w<=Width && draw.r.y+draw.r.h<=Height);
  for(const auto& hit:flight.hits)
   check(hit.r.x>=0 && hit.r.y>=0 && hit.r.x+hit.r.w<=Width && hit.r.y+hit.r.h<=Height);
  // Move three different physical axes to capture Pitch, Roll and Yaw.
  for(auto [action,index]:{std::pair<Action,int>{PitchAxis,1},{RollAxis,0},{YawAxis,2}}){
   click(flight,fs,100+action);
   fs.devices[0].axes[index]=.90f;
   flight.pollCapture(fs);
   check(flight.capture==-1);
   check(flight.cfg.bindings[stick.id][action].kind==4);
   check(flight.cfg.bindings[stick.id][action].index==index);
   fs.devices[0].axes[index]=.5f;
  }
  float axis=0.f;
  fs.devices[0].axes[1]=.82f;
  check(flight.axis(PitchAxis,fs,axis)&&near(axis,.82f));
  click(flight,fs,300+PitchAxis);
  check(flight.axis(PitchAxis,fs,axis)&&near(axis,.18f));
  fs.devices[0].axes[0]=.17f;
  check(flight.axis(RollAxis,fs,axis)&&near(axis,.17f));
  fs.devices[0].axes[2]=.63f;
  check(flight.axis(YawAxis,fs,axis)&&near(axis,.63f));
  const auto file=std::filesystem::temp_directory_path()/
    ("dogfight-flight-axes-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))/
    "settings.txt";
  check(flight.cfg.save(file));
  Config restored;restored.load(file);
  for(Action a:{PitchAxis,RollAxis,YawAxis})
   check(restored.bindings[stick.id][a].kind==4 &&
         restored.bindings[stick.id][a].index==flight.cfg.bindings[stick.id][a].index);
  check(restored.bindings[stick.id][PitchAxis].invert);
  std::filesystem::remove_all(file.parent_path());
 }
 Model m;Snapshot s;Device d;d.id="stick";d.name=L"X56 H.O.T.A.S. Stick (HID)";d.axes={.73f,.31f,.5f,.2f,.8f,.65f,.1f,.9f};s.devices.push_back(d);m.selected=d.id;m.go(Page::Controls);click(m,s,36);click(m,s,35);check(m.page==Page::Axes);click(m,s,1601);click(m,s,1007);check(m.axisIndex==7);click(m,s,1600);click(m,s,1000);click(m,s,1621);click(m,s,1627);click(m,s,1611);check(m.cfg.axes["stick"][0].invert);check(m.cfg.axes["stick"][0].deadzone==1);m.cfg.bindings["stick"][LookX]={4,0};float v;check(m.axis(LookX,s,v)&&near(v,m.cfg.axes["stick"][0].process(.73f)));click(m,s,1630);check(m.cfg.axes["stick"][0].minimum==0);s.devices[0].axes[0]=.1f;click(m,s,1630);s.devices[0].axes[0]=.45f;click(m,s,1631);s.devices[0].axes[0]=.9f;click(m,s,1632);check(near(m.cfg.axes["stick"][0].minimum,.1f)&&near(m.cfg.axes["stick"][0].center,.45f)&&near(m.cfg.axes["stick"][0].maximum,.9f));
 auto p=std::filesystem::temp_directory_path()/("dogfight-axis-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))/"settings.txt";check(m.cfg.save(p));Config c;c.load(p);check(near(c.axisSettings("stick",0).center,.45f)&&c.axisSettings("stick",0).invert&&c.axisSettings("stick",0).curve==110);check(near(c.axisSettings("other",0).process(.23f),.23f));std::filesystem::remove_all(p.parent_path());
 click(m,s,1633);check(near(m.cfg.axisSettings("stick",0).process(.7f),.7f));for(int n:{0,1,2,8}){s.devices[0].axes.resize(n,.5f);m.layout(s);for(auto& d:m.draws)check(d.r.x>=0&&d.r.y>=0&&d.r.x+d.r.w<=Width&&d.r.y+d.r.h<=Height);for(auto h:m.hits)check(h.r.x>=0&&h.r.y>=0&&h.r.x+h.r.w<=Width&&h.r.y+h.r.h<=Height);}s.devices.clear();m.layout(s);click(m,s,4);check(m.page==Page::Controls);std::cout<<"Axis calibration, mapping, deadzones, gain, curve, inversion, persistence, paging, layout and disconnect: PASS\n";
}