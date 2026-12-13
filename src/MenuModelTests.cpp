
#include "MenuModel.h"
#include <cassert>
#include <iostream>
#include <chrono>
using namespace dogui;
static void click(Model& m,Snapshot& s,int id){m.layout(s);for(auto h:m.hits)if(h.id==id){m.click(h.r.x+h.r.w*.5f,h.r.y+h.r.h*.5f,s);return;}assert(false);}

static bool hasHit(const Model& m,int id){for(auto h:m.hits)if(h.id==id)return true;return false;}
static void testSurfaceLabels(){
 assert(std::wstring(names[PitchForward])==L"Pitch down (elevator)");
 assert(std::wstring(names[PitchAft])==L"Pitch up (elevator)");
 assert(std::wstring(names[RollLeft])==L"Roll left (ailerons)");
 assert(std::wstring(names[RollRight])==L"Roll right (ailerons)");
 assert(std::wstring(names[YawLeft])==L"Yaw left (rudder)");
 assert(std::wstring(names[YawRight])==L"Yaw right (rudder)");
 assert(std::wstring(names[Increase])==L"Throttle increase (all)");
 assert(std::wstring(names[Decrease])==L"Throttle decrease (all)");
}
static void testBindingPages(){
 Model m;Snapshot s;Device d;d.id="test-hotas";d.name=L"X56 H.O.T.A.S. Throttle (HID)";d.axes={.2f,.8f};d.buttons={0,0};s.devices.push_back(d);m.selected=d.id;m.go(Page::Controls);
 m.cfg.bindings[d.id][LeftAxis]={4,0,0,true};m.cfg.bindings[d.id][Camera]={2,1};m.cfg.axes[d.id][0].deadzone=7;
 const Action general[]={PitchForward,PitchAft,RollLeft,RollRight,YawLeft,YawRight,Camera};
 const Action axes[]={PitchAxis,RollAxis,YawAxis,ThrottleAxis,LeftAxis,RightAxis,LookX,LookY};
 for(int pass=0;pass<2;++pass){
  bool axesPage=pass==1;
  click(m,s,axesPage?36:37);m.layout(s);
  assert(m.axisBindingsPage==axesPage&&hasHit(m,36)&&hasHit(m,37));
  for(int i=0;i<ActionCount;++i){
   const auto action=static_cast<Action>(i);
   const bool visible=axesPage?isAxis(action):
      std::find(std::begin(general),std::end(general),action)!=std::end(general);
   assert(hasHit(m,100+i)==visible);
  }
  if(axesPage){
   for(auto a:axes)assert(hasHit(m,100+a));
   assert(hasHit(m,35)); // Configure axes is available below all eight bindings.
   assert(!hasHit(m,38)&&!hasHit(m,39)); // Axis bindings no longer require paging.
  }else{
   for(auto a:general)assert(hasHit(m,100+a));
   assert(!hasHit(m,35));assert(hasHit(m,40));
  }
  for(auto h:m.hits)assert(h.r.y+h.r.h<=Height);
  for(auto& dr:m.draws)assert(dr.r.y+dr.r.h<=Height);
  if(!axesPage){
   click(m,s,39);m.layout(s);
   for(Action a:{Increase,Decrease,LeftIncrease,LeftDecrease,RightIncrease,RightDecrease})
    assert(hasHit(m,100+a));
   for(Action a:general)assert(!hasHit(m,100+a));
   click(m,s,40);m.layout(s);assert(m.bindingOffset==0&&hasHit(m,100+Camera));
   click(m,s,39);m.layout(s);assert(m.bindingOffset==7&&hasHit(m,100+Increase));
   click(m,s,38);m.layout(s);
  }
 }
 click(m,s,100+RightAxis);assert(m.capture==RightAxis);click(m,s,37);assert(m.capture==-1);click(m,s,36);click(m,s,35);assert(m.page==Page::Axes);click(m,s,4);assert(m.page==Page::Controls&&m.axisBindingsPage);
 assert(m.cfg.bindings[d.id][LeftAxis].invert&&m.cfg.bindings[d.id][Camera].index==1&&m.cfg.axes[d.id][0].deadzone==7);
 click(m,s,30);click(m,s,400);m.layout(s);for(int i=0;i<ActionCount;++i)assert(!hasHit(m,100+i));assert(!hasHit(m,35));click(m,s,37);m.layout(s);for(int i=0;i<ActionCount;++i)assert(hasHit(m,100+i)==(std::find(std::begin(general),std::end(general),static_cast<Action>(i))!=std::end(general)));for(auto a:general)assert(hasHit(m,100+a));
}
int main(){testSurfaceLabels();testBindingPages();Model m;Snapshot s;Device d;d.id="device1";d.name=L"Example HOTAS";d.axes={.5f,.2f};d.buttons={0,0};d.hats={0};s.devices.push_back(d);
click(m,s,2);assert(m.page==Page::Settings);click(m,s,5);assert(m.page==Page::Graphics);click(m,s,10);assert(!m.cfg.vsync);click(m,s,11);assert(m.cfg.cap==30);click(m,s,12);assert(m.cfg.fov==65);click(m,s,6);click(m,s,20);assert(m.cfg.master==0);click(m,s,7);
click(m,s,100+Camera);s.keys['K']=true;m.pollCapture(s);assert(m.cfg.bindings["keyboard"][Camera].index=='K');assert(m.down(Camera,s));s.keys['K']=false;
click(m,s,39);click(m,s,39);click(m,s,100+Increase);s.keys['K']=true;m.pollCapture(s);assert(m.capture==-1&&m.cfg.bindings["keyboard"][Increase].index==16);s.keys['K']=false;
click(m,s,38);click(m,s,38);click(m,s,30);assert(m.selecting);click(m,s,401);assert(m.selected=="device1");click(m,s,36);click(m,s,100+ThrottleAxis);s.devices[0].axes[1]=.8f;m.pollCapture(s);float v=0;assert(m.axis(ThrottleAxis,s,v)&&v>.79f);click(m,s,300+ThrottleAxis);assert(m.axis(ThrottleAxis,s,v)&&v<.21f);
click(m,s,37);click(m,s,100+Camera);s.devices[0].buttons[1]=1;m.pollCapture(s);assert(m.down(Camera,s));click(m,s,200+Camera);assert(!m.down(Camera,s));click(m,s,39);click(m,s,39);click(m,s,100+LeftIncrease);s.devices[0].hats[0]=3;m.pollCapture(s);assert(m.down(LeftIncrease,s));
auto p=std::filesystem::temp_directory_path()/("dogui-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))/"settings.txt";assert(m.cfg.save(p));Config cfg;cfg.load(p);assert(cfg.fov==65&&cfg.cap==30&&cfg.master==0&&cfg.bindings["device1"][ThrottleAxis].invert);std::filesystem::remove(p);std::filesystem::remove(p.parent_path());
for(Page p:{Page::Home,Page::Settings,Page::Graphics,Page::Audio,Page::Controls}){m.go(p);m.layout(s);for(auto h:m.hits)assert(h.r.x>=0&&h.r.y>=0&&h.r.x+h.r.w<=Width&&h.r.y+h.r.h<=Height);for(auto& d:m.draws)assert(d.r.x>=0&&d.r.y>=0&&d.r.x+d.r.w<=Width&&d.r.y+d.r.h<=Height);}
m.go(Page::Home);click(m,s,1);assert(m.page==Page::Play);
assert(m.playSetup.team==Team::Unselected&&m.situations.size()==1&&m.playSetup.situationId.empty()&&!m.selectedSituation());m.layout(s);assert(!hasHit(m,55));
click(m,s,50);assert(m.playSetup.team==Team::Blue);click(m,s,51);assert(m.playSetup.team==Team::Red);
click(m,s,52);assert(m.situationOpen);m.layout(s);assert(hasHit(m,60));assert(!hasHit(m,55));assert(!hasHit(m,5)&&!hasHit(m,6)&&!hasHit(m,7));
for(auto h:m.hits)assert(h.r.x>=0&&h.r.y>=0&&h.r.x+h.r.w<=Width&&h.r.y+h.r.h<=Height);
for(auto& d:m.draws)assert(d.r.x>=0&&d.r.y>=0&&d.r.x+d.r.w<=Width&&d.r.y+d.r.h<=Height);
click(m,s,60);assert(!m.situationOpen&&m.canStart());assert(m.selectedSituation()->id=="stationary_5000ft");
click(m,s,55);assert(m.page==Page::Playing&&m.playSetup.team==Team::Red);m.back();assert(m.page==Page::Home);
click(m,s,1);click(m,s,50);assert(m.playSetup.team==Team::Blue);click(m,s,55);assert(m.page==Page::Playing&&m.playSetup.team==Team::Blue);m.back();assert(m.page==Page::Home);
assert(StationaryAltitudeMetres==1524.0);
for(int i=0;i<=360;++i)for(float p:{-1.55f,-.24f,0.f,.24f,1.55f}){float y=i*3.14159265358979323846f/180.f;auto o=orbitOffset(y,p);assert(std::abs(std::sqrt(o.x*o.x+o.y*o.y+o.z*o.z)-26.0)<.00001);assert(std::abs(o.x+26*std::cos(p)*std::sin(y))<.00001);assert(std::abs(o.y+26*std::sin(p))<.00001);assert(std::abs(o.z+26*std::cos(p)*std::cos(y))<.00001);}
assert(orbitOffset(0,0).z<0&&orbitOffset(3.14159265f,0).z>0);
// Chase zoom is bidirectional, bounded, and maintains the aircraft as the orbit target.
assert(chaseRadiusAfterWheel(26.0,0.0f)==26.0);
assert(chaseRadiusAfterWheel(26.0,1.0f)<26.0);
assert(chaseRadiusAfterWheel(26.0,-1.0f)>26.0);
assert(chaseRadiusAfterWheel(7.0,12.0f)==7.0);
assert(chaseRadiusAfterWheel(400.0,-12.0f)==400.0);
const auto closeOrbit=orbitOffset(.8f,-.24f,chaseRadiusAfterWheel(26.0,2.0f));
const auto farOrbit=orbitOffset(.8f,-.24f,chaseRadiusAfterWheel(26.0,-2.0f));
assert(std::sqrt(closeOrbit.x*closeOrbit.x+closeOrbit.y*closeOrbit.y+closeOrbit.z*closeOrbit.z)<26.0);
assert(std::sqrt(farOrbit.x*farOrbit.x+farOrbit.y*farOrbit.y+farOrbit.z*farOrbit.z)>26.0);
click(m,s,1);click(m,s,52);m.back();assert(m.page==Page::Home&&!m.situationOpen);assert(m.cfg.fov==65&&m.cfg.cap==30&&m.cfg.bindings["device1"][ThrottleAxis].invert);std::cout<<"Menu navigation, graphics/audio state, keyboard/button/hat/axis capture, conflicts, invert, persistence, layout bounds: PASS\n";
}