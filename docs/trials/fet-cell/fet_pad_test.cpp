#include "FetCell.h"
#include <iostream>
#include <iomanip>
#include <complex>
#include <ctime>
#include <vector>
using namespace studio_fet;
constexpr double pi=3.141592653589793;
double db(double x){return 20.*std::log10(std::max(1e-30,x));}
double ns(){timespec t;clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t);return t.tv_sec*1e9+t.tv_nsec;}
int main(){
 std::cout<<std::setprecision(10)<<"pad_V_per_FS,alpha,gr,peak,actual_GR,THD_pct,H2_dBc,H3_dBc\n";
 for(double pad:{.01,.03,.1})for(double alpha:{0.,.5})for(double gr:{1.,3.,6.,12.})for(double level:{.126,.5,1.}){
  constexpr int N=4096;std::complex<double> h[21]{};
  for(int i=0;i<N;++i){double p=2*pi*i/N,x=level*std::sin(p);
   // Same voltage-domain cell and gain, change the input/output calibration only.
   double q=pad/FetCell::voltsPerFS,y=FetCell::process(x*q,gr,alpha).y/q;
   for(int k=1;k<=20;++k)h[k]+=y*std::polar(1.,-k*p);}
  double thd=0.;for(int k=2;k<=20;++k)thd+=std::norm(h[k]);
  std::cout<<pad<<','<<alpha<<','<<gr<<','<<level<<','<<-db(2*std::abs(h[1])/(N*level))<<','<<100*std::sqrt(thd/std::norm(h[1]))<<','<<db(std::abs(h[2]/h[1]))<<','<<db(std::abs(h[3]/h[1]))<<'\n';
 }
 // Benchmark isolated core only, varying gain and signal to avoid constant folding.
 volatile double sink=0.;constexpr int N=262144;std::vector<double>x(N),gr(N);
 for(int i=0;i<N;i++){x[i]=.2*std::sin(i*.11)+.1*std::sin(i*.279);gr[i]=6.+5.8*std::sin(i*.0003);}
 std::cout<<"timing,mode,median_ns\n";
 for(int mode=0;mode<3;mode++){std::vector<double> t;for(int run=0;run<5;++run){double y=0.,start=ns();for(int i=0;i<N;++i)y+=mode==0?x[i]*std::exp(-FetCell::dbK*gr[i]):FetCell::process(x[i],gr[i],mode==1?0.:.5).y;t.push_back((ns()-start)/N);sink+=y;}std::sort(t.begin(),t.end());std::cout<<"timing,"<<mode<<','<<t[2]<<'\n';}
}
