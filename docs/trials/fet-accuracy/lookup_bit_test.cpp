#include "FetFeedback.h"
#include "FetFeedback_before.h"
#include <iostream>
#include <random>
#include <cstring>
int main(){
 std::mt19937_64 r(123);std::uniform_real_distribution<double> rand(0.,1.);
 long long n=0,diff=0,feedbackDiff=0;double maxErr=0.;
 for(double ratio:{4.,8.,12.,20.})for(double width:{5.,9.,14.}){
  studio_fet::ControlTable a;studio_fet_before::ControlTable b;a.prepare(ratio,width);b.prepare(ratio,width);
  for(int i=0;i<500000;++i){
   const double x=rand(r)*(a.hi*1.5);
   auto p=a.get(x);auto q=b.get(x);
   diff+=std::memcmp(&p,&q,sizeof p)!=0;n++;
  }
  auto sa=studio_fet::Settings::make(192000,ratio,width,.00002,.1,90.,1000.,4.,9.,.25,.01);
  auto sb=studio_fet_before::Settings::make(192000,ratio,width,.00002,.1,90.,1000.,4.,9.,.25,.01);
  studio_fet::Feedback fa;studio_fet_before::Feedback fb;
  for(int i=0;i<96000;++i){
   const double x=i<48000?.8*std::sin(i*.123):2.*rand(r)-1.;
   const double y=fa.process(x,sa,a),z=fb.process(x,sb,b);
   feedbackDiff+=std::memcmp(&y,&z,sizeof y)!=0;maxErr=std::max(maxErr,std::abs(y-z));
  }
 }
 std::cout<<"lookup cases "<<n<<" differing bits "<<diff<<"; feedback samples "<<12*96000<<" differing bits "<<feedbackDiff<<" max difference "<<maxErr<<"\n";
 return diff||feedbackDiff;
}
