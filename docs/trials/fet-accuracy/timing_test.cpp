#include "FetFeedback.h"
#include <iostream>
#include <iomanip>
using namespace studio_fet;
int main(){
 std::cout<<"ratio,width,attack_us,target_gr,feedforward_attack_us,feedback_attack_us,feedforward_release_ms,feedback_release_ms,steady_gr\n";
 constexpr double rate=192000.,release=.1;
 for(double ratio:{4.,8.,12.,20.})for(double width:{5.,9.,14.})for(double attack:{.00002,.0008,.030})for(double target:{3.,12.,24.}){
  ControlTable lut;lut.prepare(ratio,width);auto s=Settings::make(rate,ratio,width,attack,release,0.,1000.,1.,0.,.25,.01);
  Feedback f;double env=0.,g=0.,a0=std::exp(-1./(attack*rate)),r0=std::exp(-1./(release*rate));
  const double k=1.-1./ratio;
  const double over=target>=k*width*.5?target/k:std::sqrt(2.*width*target/k)-width*.5;
  double x=std::pow(10.,(-18.+over)/20.);
  int a=-1,b=-1,c=-1,d=-1;
  for(int i=0;i<(int)(rate*.3);++i){
   env=a0*env+(1-a0)*x;g=forwardGain(20*std::log10(std::max(1e-12,env))+18,ratio,width);
   f.process(x,s,lut);
   if(a<0&&g>=target*.63212056)a=i+1;
   if(b<0&&f.gr>=target*.63212056)b=i+1;
  }
  const double steady=f.gr;
  for(int i=0;i<(int)(rate*2.);++i){
   env=r0*env;g=forwardGain(20*std::log10(std::max(1e-12,env))+18,ratio,width);
   f.process(0.,s,lut);
   if(c<0&&g<=target*.36787944)c=i+1;
   if(d<0&&f.gr<=steady*.36787944)d=i+1;
   if(c>0&&d>0)break;
  }
  std::cout<<ratio<<","<<width<<","<<attack*1e6<<","<<target<<","<<a/rate*1e6<<","<<b/rate*1e6<<","<<c/rate*1000<<","<<d/rate*1000<<","<<steady<<"\n";
 }
}
