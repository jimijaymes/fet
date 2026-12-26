#include "FetCell.h"
#include <iostream>
#include <iomanip>
#include <array>
#include <ctime>
using namespace studio_fet;
constexpr double pi=3.141592653589793;
static double db(double x){return 20.*std::log10(std::max(1e-30,x));}
struct FF {
 double env=0.,gr=0.;
 double step(double x,double ratio,double width,double attack,double release,double sr){
  const double a=std::exp(-1./((std::abs(x)>env?attack:release)*sr));
  env=a*env+(1.-a)*std::abs(x);
  gr=forwardGain(db(std::max(1e-12,env))+18,ratio,width);
  return x*std::exp(-FetCell::dbK*gr);
 }
};
int main(){
 std::cout<<std::setprecision(10);
 std::cout<<"ratio,attack_us,release_ms,scale,old_steady_GR,new_steady_GR,old_attack_63_us,new_attack_63_us,old_release_63_ms,new_release_63_ms,fb_exhaustions,gate_forward,mean_iters,max_residual\n";
 for(int ratio:{4,8,12,20})for(double attack:{.00002,.0008,.030})for(double scale:{1.,double(ratio)}){
  constexpr int rate=192000;const double release=.100;FF ff;FeedbackTrial fb;
  const double lo=.01,hi=.7,target=forwardGain(db(hi)+18,ratio,5.),goal=.63*target;
  double atA=-1.,atB=-1.,relA=-1.,relB=-1.,maxR=0.,steadyA=0.,steadyB=0.;
  long long steps=0;
  for(int i=0;i<rate/2;++i){ff.step(lo,ratio,5.,attack,release,rate);fb.process(lo,ratio,5.,attack,release,rate,.5,scale);}
  for(int i=0;i<rate*2;++i){
   ff.step(hi,ratio,5.,attack,release,rate);fb.process(hi,ratio,5.,attack,release,rate,.5,scale);
   maxR=std::max(maxR,fb.residual);
   if(atA<0.&&ff.gr>=goal)atA=1e6*(i+1)/rate;
   if(atB<0.&&fb.gr>=goal)atB=1e6*(i+1)/rate;
   ++steps;
  }
  steadyA=ff.gr;steadyB=fb.gr;
  const double rGoal=target*.37;
  for(int i=0;i<rate*3;++i){
   ff.step(lo,ratio,5.,attack,release,rate);fb.process(lo,ratio,5.,attack,release,rate,.5,scale);
   maxR=std::max(maxR,fb.residual);
   if(relA<0.&&ff.gr<=rGoal)relA=1000.*(i+1)/rate;
   if(relB<0.&&fb.gr<=rGoal)relB=1000.*(i+1)/rate;
   ++steps;
  }
  std::cout<<ratio<<','<<attack*1e6<<','<<release*1000<<','<<scale<<','<<steadyA<<','<<steadyB<<','<<atA<<','<<atB<<','<<relA<<','<<relB<<','<<fb.exhausted<<','<<fb.forward<<','<<double(fb.calls)/(steps+rate/2)<<','<<maxR<<'\n';
 }
 // Reference check, high sample rate/high gain and dynamic filtered noise.
 double maxDiff=0,maxR=0;unsigned long long limits=0,fw=0,call=0;int cases=0;
 for(int rate:{48000,192000,384000})for(int ratio:{4,8,12,20})for(double alpha:{0.,.5})for(double attack:{.00002,.0008,.030}){
  FeedbackTrial a,b;double ref=0,err=0,low=0;unsigned rng=22519;
  for(int j=0;j<2048;++j){
   rng=rng*1664525u+1013904223u;low+=.19*((double(rng)/4294967296.-.5)*2-low);
   double x=(j<512?.015:j<1024?.8:j<1536?8.:.0)*(.7*std::sin(j*2*pi*997/rate)+.3*low);
   double y=a.process(x,ratio,5.,attack,.10,rate,alpha,1.);
   double z=b.process(x,ratio,5.,attack,.10,rate,alpha,1.,true);
   if(!std::isfinite(y)||!std::isfinite(z))return 2;
   err+=(y-z)*(y-z);ref+=z*z;maxR=std::max(maxR,a.residual);
  }
  maxDiff=std::max(maxDiff,std::sqrt(err/std::max(1e-30,ref)));limits+=a.exhausted;fw+=a.forward;call+=a.calls;++cases;
 }
 std::cout<<"reference\n"<<cases<<','<<db(maxDiff)<<','<<maxR<<','<<limits<<','<<fw<<','<<double(call)/(cases*2048)<<'\n';
}
