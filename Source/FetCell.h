#pragma once
#include <algorithm>
#include <cmath>
namespace studio_fet {
// Nominal reverse-biased JFET VCR, not a selected 1176 device measurement.
// UA 1176LN manual Fig.4: 27k series resistor, Q1 shunt.
// Onsemi 2N5457 typical high-current example: IDSS=5 mA, VGS(off)=-3.5 V.
// Siliconix AN105: drain-to-gate signal injection as a VCR linearizer.
// Rload, input pad, Q-bias margin and gate feedback fractions provisional.
struct FetCell {
 static constexpr double series=27000.,load=1e6,pinch=3.5,idss=.005,beta=idss/(pinch*pinch);
 static constexpr double insertion=1./(1.+series/load),voltsPerFS=.1,biasMargin=.06,biasWidth=.07;
 static constexpr double a=2.*beta*series,linear=1.+series/load,dbK=.1151292546497022842;
 struct Gate {double u,du;};
 struct Result {double y,v,gate,current,residual,dydu;int iterations;bool forward;};
 static Gate gate(double gr){
  const double t=std::exp(dbK*std::clamp(gr,0.,100.));
  const double raw=(t-1.)*linear/a,fade=biasMargin*std::exp(-std::max(gr,0.)/biasWidth);
  return {std::min(pinch,raw)-fade,raw<pinch?dbK*t*linear/a+fade/biasWidth:fade/biasWidth};
 }
 static double maxGR(){return 20.*std::log10(1.+a*pinch/linear);}
 struct J {double i,dv,du;};
 static J channel(double v,double u,double alpha){
  const double s=std::max(0.,u+alpha*v),d=std::max(0.,u-(1.-alpha)*v);
  return {beta*(s*s-d*d),2.*beta*(alpha*s+(1.-alpha)*d),2.*beta*(s-d)};
 }
 static Result solve(double x,double u,double alpha,bool ref=false){
  alpha=std::clamp(alpha,0.,.5);
  const double vin=x*voltsPerFS;
  double lo=std::min(0.,vin*insertion),hi=std::max(0.,vin*insertion);
  double v=std::clamp(vin/(linear+a*std::max(0.,u)),lo,hi);
  // Both endpoints conductive: exact stable quadratic. If both cut off,
  // use the passive divider. Only the one-ended pinch-off cases need Newton.
  int it=0;
  if(!ref){
   const double A=series*beta*(2.*alpha-1.),B=linear+a*u,disc=B*B+4.*A*vin;
   if(u>0.&&disc>=0.){
    const double n=2.*vin/(B+std::sqrt(disc));
    if(n>=lo&&n<=hi&&u+alpha*n>=0.&&u-(1.-alpha)*n>=0.)v=n;
   }
  }else v=(lo+hi)*.5;
  for(;it<(ref?80:32);++it){
   const auto j=channel(v,u,alpha);
   const double f=linear*v+series*j.i-vin;
   if(std::abs(f)<(ref?1e-14:1e-11))break;
   if(f>0.)hi=v;else lo=v;
   const double candidate=v-f/(linear+series*j.dv);
   v=!ref&&candidate>lo&&candidate<hi?candidate:(lo+hi)*.5;
  }
  const auto j=channel(v,u,alpha);
  const double vg=u-pinch+alpha*v;
  // Outside reverse-biased model scope: measure/flag, do not claim validation.
  const bool forward=vg>.45||vg-v>.45;
  return {v/(insertion*voltsPerFS),v,vg,j.i,std::abs(linear*v+series*j.i-vin),-series*j.du/(linear+series*j.dv)/(insertion*voltsPerFS),it+1,forward};
 }
 static Result process(double x,double gr,double alpha,bool ref=false){return solve(x,gate(gr).u,alpha,ref);}
};
struct Control {double gain,derivative;};
inline double forwardGain(double d,double ratio,double width){
 const double k=1.-1./ratio;
 if(d<=-width*.5)return 0.;
 if(d>=width*.5)return d*k;
 const double t=d+width*.5;return k*t*t/(2.*width);
}
// Inverse of the existing feedforward static soft knee,
// expressed in terms of POST-gain detector level above threshold.
inline Control feedbackGain(double y,double ratio,double width){
 if(y<=-width*.5)return {0.,0.};
 if(y>=width/(2.*ratio))return {(ratio-1.)*y,ratio-1.};
 const double k=1.-1./ratio,a=k/(2.*width),p=y+width*.5;
 const double t=2.*p/(1.+std::sqrt(std::max(0.,1.-4.*a*p)));
 return {a*t*t,2.*a*t/(1.-2.*a*t)};
}
struct FeedbackTrial {
 double env=0.,gr=0.,residual=0.;
 unsigned long long calls=0,exhausted=0,forward=0;
 // Nominal timing test. Same-sample implicit detector update; deliberate
 // omission of the production sidechain filters, output colour and all-buttons.
 double process(double x,double ratio,double width,double attack,double release,double rate,double alpha,double timingScale,bool ref=false){
  const double ac=std::exp(-1./(std::max(1e-6,attack)*rate*timingScale));
  const double rc=std::exp(-1./(std::max(1e-6,release)*rate*timingScale));
  const double old=env;
  double lo=0.,hi=std::max(old,std::abs(x)),e=std::clamp(old,lo,hi);
  FetCell::Result cell{};Control ctrl{};bool success=false;
  for(int i=0;i<(ref?80:40);++i){
   const double d=20.*std::log10(std::max(1e-12,e))+18.;
   ctrl=feedbackGain(d,ratio,width);const auto g=FetCell::gate(ctrl.gain);
   cell=FetCell::solve(x,g.u,alpha,ref);
   const double mag=std::abs(cell.y),c=mag>old?ac:rc;
   const double f=e-(c*old+(1.-c)*mag);
   ++calls;residual=std::abs(f);
   if(residual<(ref?1e-13:1e-11)){success=true;break;}
   if(f>0.)hi=e;else lo=e;
   const double dmagdu=cell.dydu*(cell.y<0.?-1.:1.);
   const double df=1.-(1.-c)*dmagdu*g.du*ctrl.derivative*8.68588963806504/std::max(1e-12,e);
   const double next=e-f/df;
   e=!ref&&next>lo&&next<hi?next:(lo+hi)*.5;
  }
  if(!success)++exhausted;
  if(cell.forward)++forward;
  env=e;gr=ctrl.gain;return cell.y;
 }
};
}
