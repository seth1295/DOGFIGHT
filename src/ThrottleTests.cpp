#include "MenuModel.h"
#include <cassert>
#include <chrono>
#include <iostream>
using namespace dogui;
static bool eq(float a,float b){return std::abs(a-b)<1e-5f;}
static void click(Model& m,Snapshot& s,int id){m.layout(s);for(auto h:m.hits)if(h.id==id){m.click(h.r.x+h.r.w/2,h.r.y+h.r.h/2,s);return;}throw std::runtime_error("missing hit "+std::to_string(id));}
int main(){
 // Keyboard defaults must operate both blue engines and red's shared throttle.
 Model defaults;Snapshot keyboard;ThrottleChannels defaultThrottle;
 keyboard.keys[16]=true;
 defaultThrottle.update(defaults,keyboard,.1f,0);
 assert(eq(defaultThrottle.left,.305f)&&eq(defaultThrottle.right,.305f));
 keyboard.keys[16]=false;keyboard.keys[17]=true;
 defaultThrottle.update(defaults,keyboard,.1f,0);
 assert(eq(defaultThrottle.left,.25f)&&eq(defaultThrottle.right,.25f));
 keyboard.keys[17]=false;keyboard.keys[16]=true;
 defaultThrottle.update(defaults,keyboard,.1f,1);
 assert(eq(defaultThrottle.both,.305f));
 Model m;Snapshot s;Device d;d.id="x56";d.name=L"X56 H.O.T.A.S. Throttle (HID)";d.axes={.2f,.8f,.5f};d.buttons={0,0,0};s.devices.push_back(d);m.selected=d.id;m.go(Page::Controls);click(m,s,36);
 click(m,s,100+LeftAxis);s.devices[0].axes[0]=.65f;m.pollCapture(s);assert(m.cfg.bindings[d.id][LeftAxis].index==0);
 click(m,s,100+RightAxis);s.devices[0].axes[1]=.3f;m.pollCapture(s);assert(m.cfg.bindings[d.id][RightAxis].kind==4&&m.cfg.bindings[d.id][RightAxis].index==1);
 click(m,s,100+ThrottleAxis);s.devices[0].axes[0]=.95f;m.pollCapture(s);assert(m.cfg.bindings[d.id][ThrottleAxis].kind==4&&m.cfg.bindings[d.id][ThrottleAxis].index==0);
 ThrottleChannels t;t.update(m,s,.1f,0);assert(eq(t.left,.95f)&&eq(t.right,.3f)&&eq(t.both,.25f));
 click(m,s,300+LeftAxis);t.update(m,s,.1f,0);assert(eq(t.left,.05f)&&eq(t.right,.3f)&&eq(t.both,.25f));
 s.devices[0].axes[0]=.7f;t.update(m,s,.1f,1);assert(eq(t.both,.7f)&&eq(t.left,.05f)&&eq(t.right,.3f));
 click(m,s,200+RightAxis);click(m,s,37);click(m,s,39);click(m,s,100+RightIncrease);s.devices[0].buttons[1]=1;m.pollCapture(s);assert(m.cfg.bindings[d.id][RightIncrease].kind==2);
 t.update(m,s,.1f,0);assert(eq(t.right,.355f)&&eq(t.left,.3f)&&eq(t.both,.7f));
 s.devices[0].buttons[1]=0;s.keys[16]=true;t.update(m,s,.1f,0);assert(eq(t.right,.41f)&&eq(t.both,.7f));
 click(m,s,36);click(m,s,200+ThrottleAxis);t.update(m,s,.1f,1);assert(eq(t.both,.755f)&&eq(t.left,.3f)&&eq(t.right,.41f));
 s.keys[16]=false;click(m,s,100+RightAxis);s.devices[0].axes[0]=.1f;m.pollCapture(s);assert(m.cfg.bindings[d.id][RightAxis].kind==0); // same-aircraft conflict rejected
 auto p=std::filesystem::temp_directory_path()/("dogdual-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))/"settings.txt";assert(m.cfg.save(p));Config c;c.load(p);assert(c.bindings[d.id][LeftAxis].invert&&c.bindings[d.id][RightIncrease].index==1);std::filesystem::remove_all(p.parent_path());
 m.cfg.bindings["keyboard"][Sync]={1,86};s.keys[86]=true;assert(!m.down(Sync,s));
 std::cout<<"Independent aircraft channels, shared physical inputs, isolation, conflicts and persistence: PASS\n";
}