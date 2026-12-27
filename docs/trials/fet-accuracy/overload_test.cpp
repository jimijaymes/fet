#include "FetFeedback.h"
#include <iostream>
#include <cmath>
using namespace studio_fet;
int main(){
 std::cout<<"rate,ratio,attack,pad,amplitude,forward,exhaust,max_gr,max_abs_y\n";
 for(double rate:{48000.,192000.,384000.})for(double r:{4.,20.})for(double a:{.00002,.0008,.030})for(double pad:{.001,.003,.01,.03})for(double amplitude:{1.,16.,64.,256.,512.,1024.}){
  ControlTable lut;lut.prepare(r,5.);Feedback f;
  auto s=Settings::make(rate,r,5.,a,.05,90.,1000.,1.,0.,.25,pad);
  double peak=0,gr=0;for(int i=0;i<(int)(rate*.10);++i){
   const double t=i/rate;
   const double x=t<.01||t>.08?0.:amplitude*std::cos(6.283185307179586*1000*t);
   double y=f.process(x,s,lut);peak=std::max(peak,std::abs(y));gr=std::max(gr,f.gr);
  }
  std::cout<<rate<<","<<r<<","<<a<<","<<pad<<","<<amplitude<<","<<f.stats.forward<<","<<f.stats.exhausted<<","<<gr<<","<<peak<<"\n";
 }
}
