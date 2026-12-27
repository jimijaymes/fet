#pragma once
#include "FetCell.h"
#include <array>
#include <limits>
namespace studio_fet {
// Exact piecewise solution to the same square-law VCR; all computations
// in double, normalized audio in/out. No Newton solve in the cell.
// Negative input swaps channel endpoints, including the gate fraction.
struct ExactCell {
 static FetCell::Result solve(double x,double u,double alpha,double pad=.1){
  constexpr double k=FetCell::series*FetCell::beta,L=FetCell::linear;
  const double a=x>=0?alpha:1.-alpha,sign=x>=0?1.:-1.,z=std::abs(x)*pad;
  const double vpass=z/L;
  double v=vpass;
  if(u<=0.){
   if(a>0. && u+a*vpass>0.){
    const double edge=-u/a,w=z-L*edge;
    v=edge+2.*w/(L+std::sqrt(L*L+4.*k*a*a*w));
   }
  }else{
   // At the drain endpoint's cutoff boundary, evaluate input voltage.
   const double edge=a<1.?u/(1.-a):std::numeric_limits<double>::infinity();
   const double B=L+2.*k*u,A=k*(2.*a-1.);
   if(vpass<=edge || z<=edge*(B+A*edge)){
    v=2.*z/(B+std::sqrt(std::max(0.,B*B+4.*A*z)));
   }else{
    const double C=z-k*u*u,b=L+2.*k*u*a;
    v=2.*C/(b+std::sqrt(b*b+4.*k*a*a*C));
   }
  }
  v=sign*v;
  const auto j=FetCell::channel(v,u,alpha);
  const double vg=u-FetCell::pinch+alpha*v;
  const double inv=FetCell::linear/pad;
  return {v*inv,v,vg,j.i,std::abs(L*v+FetCell::series*j.i-sign*z),
          -FetCell::series*j.du/(L+FetCell::series*j.dv)*inv,1,vg>.45||vg-v>.45};
 }
};
// Uniform table in *linear post-cell envelope*, with analytic endpoint
// derivatives, Hermite interpolation and explicit no-GR/max-GR endpoints.
// Built only when ratio or knee changes, never allocating in callback.
struct ControlTable {
 static constexpr int N=2048;
 struct P {double u,du,gr,dgr;};
 struct Cubic {double y,m,c,d;};
 struct Segment {Cubic u,gr;};
 std::array<Segment,N> segments{};
 double ratio=0,width=0,lo=0,hi=0,step=0,invStep=0,maxGain=0;
 static P exact(double e,double r,double w){
  const auto ctrl=feedbackGain(20.*std::log10(std::max(e,1e-12))+18.,r,w);
  const double gr=std::min(FetCell::maxGR(),ctrl.gain);
  const double d=ctrl.gain>FetCell::maxGR()?0.:ctrl.derivative*8.68588963806504/std::max(e,1e-12);
  const auto g=FetCell::gate(gr);
  return {g.u,g.du*d,gr,d};
 }
 void prepare(double r,double w){
  if(r==ratio&&w==width)return;
  ratio=r;width=w;
  lo=std::pow(10.,(-18.-w*.5)/20.);
  hi=std::pow(10.,(-18.+FetCell::maxGR()/(r-1.))/20.);
  step=(hi-lo)/N;invStep=1./step;
  std::array<P,N+1> points{};
  for(int i=0;i<=N;++i)points[i]=exact(lo+step*i,r,w);
  // Only the interior one-sided slope belongs in the last segment.
  points[0]={-FetCell::biasMargin,0.,0.,0.};
  const double g=FetCell::maxGR(),d=(r-1.)*8.68588963806504/hi;
  points[N]={FetCell::pinch,FetCell::dbK*std::exp(FetCell::dbK*g)*FetCell::linear/FetCell::a*d,g,d};
  maxGain=g;
  auto make=[&](double y0,double y1,double d0,double d1){
   const double m=d0*step,n=d1*step;
   return Cubic{y0,m,3.*(y1-y0)-2.*m-n,2.*(y0-y1)+m+n};
  };
  for(int i=0;i<N;++i){
   const auto& a=points[i];const auto& b=points[i+1];
   segments[i]={make(a.u,b.u,a.du,b.du),make(a.gr,b.gr,a.dgr,b.dgr)};
  }
 }
 P get(double e) const{
  if(e<=lo)return {-FetCell::biasMargin,0.,0.,0.};
  if(e>=hi)return {FetCell::pinch,0.,maxGain,0.};
  const double x=(e-lo)*invStep;
  const int i=std::min(N-1,(int)x);
  const double t=x-i;
  const auto& p=segments[i];
  auto interp=[&](const Cubic& v){
   return std::array<double,2>{v.y+t*(v.m+t*(v.c+t*v.d)),(v.m+t*(2.*v.c+3.*t*v.d))*invStep};
  };
  const auto u=interp(p.u),g=interp(p.gr);
  return {u[0],u[1],g[0],g[1]};
 }
};
// Filter is affine in the *candidate* output sample given previous state.
// Its state is advanced exactly once after accepting the feedback root.
// With bell=0 the SVF is bypassed entirely. HP=0 is useful for test fixtures.
struct Sidechain {
 double x=0,hp=0,band=0,low=0;
 struct Coeff {
  double h=1.,g=0.,r=1.,a=1.,bell=0.;bool highpass=true;
  static Coeff make(double rate,double hpHz,double bellHz=1000.,double q=1.,double bellDb=0.){
   Coeff c;c.highpass=hpHz>0.;
   c.h=1./(1.+2.*3.14159265358979323846*hpHz/rate);
   c.g=std::tan(3.14159265358979323846*std::min(bellHz,.45*rate)/rate);
   c.r=1./q;c.a=1./(1.+c.g*(c.g+c.r));
   c.bell=std::pow(10.,bellDb/20.)-1.;return c;
  }
 };
 std::array<double,2> affine(const Coeff& c) const{
  const double h=c.highpass?c.h:1.,b=c.highpass?c.h*(hp-x):0.;
  return {h*(1.+c.bell*c.g*c.a),b+c.bell*(c.g*(b-(c.r+c.g)*band-low)*c.a+band)};
 }
 void commit(double y,const Coeff& c){
  hp=c.highpass?c.h*(hp+y-x):y;x=y;
  // Keep the state warm even when bell gain is zero (automation).
  const double high=(hp-(c.r+c.g)*band-low)*c.a,bp=c.g*high+band,lp=c.g*bp+low;
  band=c.g*high+bp;low=c.g*bp+lp;
 }
};
struct Settings {
 double ratio=4.,width=5.,ac=0.,rc=0.,alpha=.5,pad=.01;
 Sidechain::Coeff sc{};
 static Settings make(double rate,double ratio,double width,double attack,double release,double hpHz,double bellHz=1000.,double q=1.,double bellDb=0.,double alpha=.5,double pad=.01){
  Settings s;s.ratio=ratio;s.width=width;
  // Calibrate separately to the prior digital timing at a 12 dB
  // amplitude step, not to measured hardware. The different feedback
  // topology intentionally has different timings at other GR levels.
  // Columns are 5, 9 and 14 dB knee; rows 4/8/12/20.
  constexpr double atk[4][3]={{2.29,2.27,2.20},{2.66,2.58,2.44},{2.82,2.72,2.54},{2.94,2.83,2.60}};
  constexpr double rel[4][3]={{4.,4.,3.94},{8.,8.,7.10},{12.,12.,9.50},{20.,20.,12.88}};
  const int ri=ratio==4.?0:ratio==8.?1:ratio==12.?2:3;
  const int wi=width==5.?0:width==9.?1:2;
  s.ac=std::exp(-1./(attack*rate*atk[ri][wi]));s.rc=std::exp(-1./(release*rate*rel[ri][wi]));
  s.sc=Sidechain::Coeff::make(rate,hpHz,bellHz,q,bellDb);s.alpha=alpha;s.pad=pad;return s;
 }
};
struct Feedback {
 double env=0.,gr=0.;
 Sidechain sc{};
 struct Stats {unsigned long long calls=0,exhausted=0,forward=0,causal=0;double residual=0.;};
 Stats stats{};
 // Direct and LUT versions solve identical discrete-time equations. Slow
 // verification uses original bracketed cell and independent bisection.
 template<bool Reference=false,bool Lookup=true>
 double process(double x,const Settings& s,const ControlTable& lut){
  const auto ab=sc.affine(s.sc);const double A=ab[0],B=ab[1],old=env;
  // A passive cell output is between 0 and x. Bound the *new*
  // envelope by the release-to-zero and maximum possible attack.
  const double maxMag=std::max(std::abs(B),std::abs(A*x+B));
  double lo=s.rc*old,hi=old+(1.-s.ac)*std::max(0.,maxMag-old),e=old;
  FetCell::Result cell{};ControlTable::P ctrl{};
  auto evaluate=[&](double at){
   if constexpr(Lookup&&!Reference)ctrl=lut.get(at);
   else ctrl=ControlTable::exact(at,s.ratio,s.width);
   if constexpr(Reference){
    cell=FetCell::solve(x*s.pad/FetCell::voltsPerFS,ctrl.u,s.alpha,true);
    cell.y*=FetCell::voltsPerFS/s.pad;cell.dydu*=FetCell::voltsPerFS/s.pad;
   }else cell=ExactCell::solve(x,ctrl.u,s.alpha,s.pad);
   const double detector=A*cell.y+B,mag=std::abs(detector),c=mag>old?s.ac:s.rc;
   const double f=at-(c*old+(1.-c)*mag);
   const double df=1.-(1.-c)*(detector<0.?-1.:1.)*A*cell.dydu*ctrl.du;
   ++stats.calls;return std::array<double,2>{f,df};
  };
  // Opposite-polarity sidechain memory can flip the rectifier sign
  // as the cell attenuates, turning same-sample negative feedback into
  // positive feedback with multiple roots. Use the previous gate for
  // this sample when cancellation is possible within the step's bounds.
  // This is an explicit causal integration step in that corner only.
  if(A*x*B<0.){
   // Same guard in both reference and optimized paths. The added
   // 10 uV margin exceeds the measured table error by over 10x.
   const auto high=lut.get(hi);
   // Conservative lower bound on |y| from maximum channel conductance.
   // It avoids a second circuit solve when the filter cannot reverse sign.
   const double conduct=FetCell::a*(std::max(0.,high.u+1.e-5)+std::abs(x)*s.pad/FetCell::linear);
   const double minY=std::abs(x)*FetCell::linear/(FetCell::linear+conduct);
   if(std::abs(A)*minY<=std::abs(B)){
    evaluate(e);
    const double mag=std::abs(A*cell.y+B),c=mag>old?s.ac:s.rc;
    env=c*old+(1.-c)*mag;gr=ctrl.gr;stats.causal++;stats.forward+=cell.forward;
    sc.commit(cell.y,s.sc);stats.residual=0.;return cell.y;
   }
  }
  // No compression path: if candidate's envelope is below knee, the
  // fixed cutoff gate and affine detector give the exact envelope directly.
  if constexpr(!Reference){
   if(old<=lut.lo){
    auto r=evaluate(0.);
    const double next=-r[0];
    if(next<=lut.lo){
     env=next;gr=0.;sc.commit(cell.y,s.sc);stats.residual=0.;
     stats.forward+=cell.forward;return cell.y;
    }
   }
  }
  bool success=false;
  for(int i=0;i<(Reference?100:48);++i){
   const auto r=evaluate(e);
   stats.residual=std::abs(r[0]);
   if(stats.residual<(Reference?2e-14:1e-11)){success=true;break;}
   if(r[0]>0.)hi=e;else lo=e;
   const double next=e-r[0]/r[1];
   e=!Reference&&r[1]>0.&&next>lo&&next<hi?next:(lo+hi)*.5;
  }
  if(!success){++stats.exhausted;evaluate(e);}
  stats.forward+=cell.forward;env=e;gr=ctrl.gr;sc.commit(cell.y,s.sc);return cell.y;
 }
};
}
