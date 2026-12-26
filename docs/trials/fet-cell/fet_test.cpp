#include "FetCell.h"
#include <iostream>
#include <iomanip>
#include <array>
#include <complex>
#include <ctime>
#include <vector>
using namespace studio_fet;
constexpr double pi=3.141592653589793;
static double db(double x){return 20.*std::log10(std::max(1e-30,x));}
int main(){
 std::cout<<std::setprecision(10);
 double maxR=0.,maxV=0.,maxDf=0.;long long cases=0,forward=0,extreme=0,hits=0,iterations=0;
 for(double alpha:{0.,.25,.5})for(double gr:{0.,.1,.25,.5,1.,2.,3.,6.,12.,20.,30.,36.,40.,48.})for(double level:{.0126,.126,.5,1.,2.,4.,16.,63.1})
  for(int j=0;j<257;++j){
   double x=level*(2.*j/256.-1.);const auto p=FetCell::process(x,gr,alpha),q=FetCell::process(x,gr,alpha,true);
   if(!std::isfinite(p.y)||std::abs(p.y)>std::abs(x)+1e-9)return 2;
   maxR=std::max(maxR,p.residual);maxV=std::max(maxV,std::abs(p.v-q.v));
   if(p.forward){++forward;if(level>4.)++extreme;}++cases;iterations+=p.iterations;if(p.iterations>32)++hits;
  }
 std::cout<<"cell_reference,cases,max_KCL_voltage_residual,max_node_V_delta,forward_flagged,forward_extreme,solver_exhaustion,mean_iterations,max_GR_dB\ncell_reference,"<<cases<<','<<maxR<<','<<maxV<<','<<forward<<','<<extreme<<','<<hits<<','<<double(iterations)/cases<<','<<FetCell::maxGR()<<'\n';
 if(maxR>1e-9||maxV>1e-9||hits>0)return 3;
 std::cout<<"harmonics,alpha,commanded_GR,drive_peak,actual_GR,THD_pct,H2_dBc,H3_dBc,gate_forward_count\n";
 for(double alpha:{0.,.25,.5})for(double gr:{0.,1.,3.,6.,12.,20.,30.,40.})for(double level:{.0126,.126,.5,1.,4.}){
  const int N=4096;std::complex<double> h[21]{};int count=0;
  for(int i=0;i<N;++i){const double p=2*pi*i/N,x=level*std::sin(p);const auto y=FetCell::process(x,gr,alpha);count+=y.forward;
   for(int k=1;k<=20;++k)h[k]+=y.y*std::polar(1.,-k*p);}
  double thd=0.;for(int k=2;k<=20;++k)thd+=std::norm(h[k]);
  std::cout<<"harmonics,"<<alpha<<','<<gr<<','<<level<<','<<-db(2*std::abs(h[1])/(N*level))<<','<<100*std::sqrt(thd/std::norm(h[1]))<<','<<db(std::abs(h[2]/h[1]))<<','<<db(std::abs(h[3]/h[1]))<<','<<count<<'\n';
 }
}
