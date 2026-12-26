#include "FetCell.h"
#include <iostream>
#include <fstream>
#include <vector>
#include <ctime>
#include <iomanip>
using namespace studio_fet;
double ns(){timespec t;clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t);return t.tv_sec*1e9+t.tv_nsec;}
int main(int argc,char**argv){
 std::ofstream raw(argv[1],std::ios::binary);
 // Coherent 7kHz, 48k host; fixed command, no envelope or output stage.
 for(double pad:{.01,.03,.1})for(double alpha:{0.,.5})for(double gr:{1.,3.,6.})for(int rate:{48000,192000,384000,768000}){
  constexpr double pi=3.141592653589793;const int N=rate/10;
  double p=pad/FetCell::voltsPerFS;
  for(int i=0;i<N;i++){double y=FetCell::process(.5*std::sin(2*pi*7000*i/rate)*p,gr,alpha).y/p;raw.write(reinterpret_cast<const char*>(&y),sizeof y);}
 }
 std::cout<<std::setprecision(8)<<"rate_hz,base_detector_ns,physical_feedback_ns\n";
 volatile double sink=0.;
 for(int rate:{48000,192000,384000}){
  constexpr int N=65536;std::vector<double> x(N);
  for(int i=0;i<N;++i)x[i]=.5*std::sin(6.283185307*997*i/rate)+.13*std::sin(6.283185307*2701*i/rate);
  for(int mode=0;mode<2;++mode){
   double env=0.;FeedbackTrial fb;const double ac=std::exp(-1./(.0001*rate)),rc=std::exp(-1./(.1*rate));std::vector<double> times;
   for(int run=0;run<5;++run){double t=ns(),y=0.;for(auto v:x){
    if(mode==0){const double c=std::abs(v)>env?ac:rc;env=c*env+(1.-c)*std::abs(v);double d=20*log10(std::max(1e-12,env))+18;double g=forwardGain(d,4.,5.);y+=v*std::exp(-FetCell::dbK*g);}
    else y+=fb.process(v,4.,5.,.0001,.1,rate,.5,1.);
   }times.push_back((ns()-t)/N);sink+=y;}
   std::sort(times.begin(),times.end());if(mode==0)std::cout<<rate<<','<<times[2]<<',';else std::cout<<times[2]<<'\n';
  }
 }
}
