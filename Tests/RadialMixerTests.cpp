#include "RadialMixer.h"
#include <cmath>
#include <cstdlib>
#include <iostream>
namespace { int failures=0; void check(bool ok,const char* msg){if(!ok){std::cerr<<"FAIL: "<<msg<<'\n';++failures;}} bool near(double a,double b,double e=1e-6){return std::abs(a-b)<=e;} }
int main()
{
 using namespace cabmicir;
 std::array<RadialMixer::IRControl,8> irs{};
 irs[0]={0.0,true,false}; irs[2]={90.0,true,false}; irs[5]={180.0,true,false};
 auto p=RadialMixer::constrainMicrophone({2.0,0.0});
 check(near(p.x,1.0)&&near(p.y,0.0),"mic is constrained to unit circle");
 check(near(RadialMixer::distanceToIR({1.0,0.0},0.0),0.0),"distance is zero at IR");
 check(near(RadialMixer::distanceToIR({0.0,0.0},0.0),0.5),"centre is half the disk diameter from perimeter");
 RadialMixer::Settings s; s.maximumDelayMs=12.0;
 auto nearSet=RadialMixer::calculate({1.0,0.0},irs,s);
 auto farSet=RadialMixer::calculate({-1.0,0.0},irs,s);
 check(nearSet[0].gain>farSet[0].gain,"gain rises near selected IR");
 check(nearSet[0].delayMs<farSet[0].delayMs,"delay falls near selected IR");
 s.distanceControlsGain=false; auto delayOnly=RadialMixer::calculate({1.0,0.0},irs,s);
 check(near(delayOnly[0].gain,1.0),"gain toggle disables distance gain");
 s.distanceControlsGain=true; s.distanceControlsDelay=false;
 auto gainOnly=RadialMixer::calculate({-1.0,0.0},irs,s);
 check(gainOnly[0].gain<1.0&&gainOnly[0].delayMs==0.0,"delay toggle disables distance delay");
 irs[2].muted=true; auto muted=RadialMixer::calculate({0.0,0.0},irs,s);
 check(!muted[2].audible&&muted[2].gain==0.0f,"mute excludes IR");
 auto solo=RadialMixer::calculate({0.0,0.0},irs,s,5);
 check(!solo[0].audible&&solo[5].audible,"solo isolates chosen IR");
 std::array<RadialMixer::IRControl,8> even{}; even[0].loaded=true;even[3].loaded=true;even[7].loaded=true;
 RadialMixer::distributeEvenly(even);
 check(near(even[0].angleDegrees,-90)&&near(even[3].angleDegrees,30)&&near(even[7].angleDegrees,150),"even spacing includes loaded IRs only");
 return failures==0?EXIT_SUCCESS:EXIT_FAILURE;
}
