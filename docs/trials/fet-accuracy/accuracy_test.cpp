#include "FetFeedback.h"
#include <iostream>
#include <iomanip>
#include <random>
#include <chrono>
#include <vector>
using namespace studio_fet;
int main(){
 std::mt19937_64 rng(42);std::uniform_real_distribution<double> rand(-1,1);
 double md=0,mr=0,der=0;long cnt=0,forward=0; 
 for(auto pad:{.001,.01,.03,.1})for(auto alpha:{0.,.125,.25,.375,.5})for(int i=0;i<30000;++i){
  double x=rand(rng)*std::pow(10.,3.*rand(rng)),u=FetCell::gate(40.*std::abs(rand(rng))).u;
  if(i%3==0)u=.1*rand(rng);
  auto a=ExactCell::solve(x,u,alpha,pad),b=FetCell::solve(x*pad/.1,u,alpha,true);
  md=std::max(md,std::abs(a.v-b.v));mr=std::max(mr,a.residual);
  der=std::max(der,std::abs(a.dydu-b.dydu*.1/pad));cnt++;forward+=a.forward;
 }
 std::cout<<std::setprecision(12)<<"cell count "<<cnt<<" max voltage delta "<<md<<" max residual "<<mr<<" max dydu delta "<<der<<" forward "<<forward<<"\n";
 for(auto ratio:{4.,8.,12.,20.})for(auto w:{5.,9.,14.}){
  ControlTable lut;lut.prepare(ratio,w);double u=0,du=0,gr=0,dgr=0;long nonmono=0;
  for(int i=0;i<=300000;++i){
   double e=lut.lo+(lut.hi-lut.lo)*i/300000.;
   auto a=lut.get(e),b=ControlTable::exact(e,ratio,w);
   u=std::max(u,std::abs(a.u-b.u));du=std::max(du,std::abs(a.du-b.du));gr=std::max(gr,std::abs(a.gr-b.gr));dgr=std::max(dgr,std::abs(a.dgr-b.dgr));nonmono+=a.du<0.;
  }
  std::cout<<"lut "<<ratio<<" "<<w<<" "<<u<<" "<<du<<" "<<gr<<" "<<dgr<<" "<<nonmono<<"\n";
 }
 // A deterministic set of correlated noise, clipped peaks, silence, HF tones
 // and extreme detector boost/cut with all 4 ratios and fastest settings.
 std::cout<<"rate,ratio,width,attack,alpha,filter,delta_direct_db,delta_lut_db,maxerr_lut,grerr,exhaust_direct,exhaust_lut,forward_lut,causal_lut,mean_eval\n";
 for(auto rate:{48000.,192000.,384000.})for(auto ratio:{4.,8.,12.,20.})for(auto w:{5.,9.,14.})for(auto attack:{.00002,.0008})for(auto alpha:{0.,.5})for(auto filter:{0,1,2}){
  ControlTable lut;lut.prepare(ratio,w);auto s=Settings::make(rate,ratio,w,attack,.05,filter?400.:20.,filter==1?12000.:1000.,filter?8.:1.,filter==1?18.:(filter==2?-18.:0.),alpha,.01);
  Feedback a,b,c;double dif=0,dil=0,energy=0,maxerr=0,grerr=0;double lp=0;
  const int N=8000;
  for(int i=0;i<N;++i){
   double t=i/rate;lp=.85*lp+.15*rand(rng);
   double x=i<1000?.001*rand(rng):i<3000?.4*std::sin(6.283185307*7100*t)+lp:i<5500?3.*std::sin(6.283185307*137*t)+.2*rand(rng):i<6500?10.*rand(rng):0.;
   double ya=a.process<true,false>(x,s,lut),yb=b.process<false,false>(x,s,lut),yc=c.process(x,s,lut);
   dif+=(ya-yb)*(ya-yb);dil+=(ya-yc)*(ya-yc);energy+=ya*ya;maxerr=std::max(maxerr,std::abs(ya-yc));grerr=std::max(grerr,std::abs(a.gr-c.gr));
  }
  std::cout<<rate<<","<<ratio<<","<<w<<","<<attack<<","<<alpha<<","<<filter<<","<<10*std::log10(dif/energy)<<","<<10*std::log10(dil/energy)<<","<<maxerr<<","<<grerr<<","<<b.stats.exhausted<<","<<c.stats.exhausted<<","<<c.stats.forward<<","<<c.stats.causal<<","<<double(c.stats.calls)/N<<"\n";
 }
}
