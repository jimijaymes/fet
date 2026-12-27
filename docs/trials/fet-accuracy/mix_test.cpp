#include <juce_dsp/juce_dsp.h>
#include <iostream>
#include <complex>
#include <cmath>
int main(){
 constexpr int N=4096;constexpr double pi=3.141592653589793;
 std::cout<<"filter,factor,latency,frequency,wet_db,unmatched_mix50_db,matched_mix50_db,matched_max_delta\n";
 for(int f=0;f<2;++f)for(int st:{1,2,3}){
  juce::dsp::Oversampling<float> os(1,st,f?juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple:juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR,true,true);
  os.initProcessing(N);os.reset();
  juce::AudioBuffer<float> b(1,N);b.clear();b.setSample(0,0,1.);
  auto base=juce::dsp::AudioBlock<float>(b);os.processSamplesUp(base);os.processSamplesDown(base);
  juce::dsp::Oversampling<float> dry(1,st,f?juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple:juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR,true,true);dry.initProcessing(N);dry.reset();
  juce::AudioBuffer<float> db(1,N);db.clear();db.setSample(0,0,1.);auto dbk=juce::dsp::AudioBlock<float>(db);dry.processSamplesUp(dbk);dry.processSamplesDown(dbk);
  auto* x=b.getReadPointer(0);auto* y=db.getReadPointer(0);double maxDelta=0.;for(int n=0;n<N;++n)maxDelta=std::max(maxDelta,std::abs(double(x[n])-y[n]));int lat=(int)std::round(os.getLatencyInSamples());
  for(int hz:{100,1000,5000,10000,15000,18000,20000,22000}){
   std::complex<double> h=0.,dh=0.;const double w=2*pi*hz/48000;
   for(int n=0;n<N;++n){const auto z=std::exp(std::complex<double>(0.,-w*n));h+=double(x[n])*z;dh+=double(y[n])*z;}
   const auto mix=(h+std::exp(std::complex<double>(0.,-w*lat)))*.5;
   std::cout<<f<<","<<(1<<st)<<","<<lat<<","<<hz<<","<<20*std::log10(std::abs(h))<<","<<20*std::log10(std::abs(mix))<<","<<20*std::log10(std::abs((h+dh)*.5))<<","<<maxDelta<<"\n";
  }
 }
}
