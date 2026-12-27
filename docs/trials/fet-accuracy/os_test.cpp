#include <juce_dsp/juce_dsp.h>
#include "FetFeedback.h"
#include <chrono>
#include <iostream>
#include <fstream>
#include <vector>
#include <random>
using namespace studio_fet;
int main(int argc,char** argv){
 if(argc<2)return 1;std::ofstream data(argv[1],std::ios::binary);
 constexpr int rate=48000,block=256,warm=rate*2,N=rate/5,total=warm+N;
 constexpr double pi=3.141592653589793;
 std::cout<<"filter,factor,mode,signal,latency,ns_per_host_stereo,gr,exhaust,forward,causal\n";
 for(int filter=0;filter<2;++filter)for(int factor:{1,2,4,8,16})for(int mode:{0,1,2})for(int signal:{0,1,2}){
  if(mode==2&&factor>8)continue;
  juce::AudioBuffer<float> buffer(2,block),dryBuffer(2,block);
  int stages=0;for(int q=factor;q>1;q/=2)++stages;
  std::unique_ptr<juce::dsp::Oversampling<float>> os,dryOS;
  if(factor>1){os=std::make_unique<juce::dsp::Oversampling<float>>(2,stages,filter?juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple:juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR,true,true);os->initProcessing(block);os->reset();dryOS=std::make_unique<juce::dsp::Oversampling<float>>(2,stages,filter?juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple:juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR,true,true);dryOS->initProcessing(block);dryOS->reset();}
  ControlTable lut;lut.prepare(4.,5.);
  auto settings=Settings::make(rate*factor,4.,5.,.00002,.05,90.,1000.,1.,0.,.25,.01);
  Feedback states[2];std::vector<float> result;result.reserve(N);
  std::mt19937 rng(91);std::uniform_real_distribution<float> noise(-1,1);
  double duration=0.;
  for(int start=0;start<total;start+=block){
   int n=std::min(block,total-start);
   for(int i=0;i<n;++i){
    int t=start+i;float x=signal==0?.5f*std::sin(2*pi*7000*t/rate):signal==1?.5f*std::sin(2*pi*7000*t/rate):.3f*noise(rng)+.7f*std::sin(2*pi*167*t/rate);
    buffer.setSample(0,i,x);buffer.setSample(1,i,x*.91f);
   }
   auto begin=std::chrono::steady_clock::now();
   if(dryOS){
    for(int c=0;c<2;++c)dryBuffer.copyFrom(c,0,buffer,c,0,n);
    auto dr=juce::dsp::AudioBlock<float>(dryBuffer).getSubBlock(0,n);
    dryOS->processSamplesUp(dr);dryOS->processSamplesDown(dr);
   }
   auto base=juce::dsp::AudioBlock<float>(buffer).getSubBlock(0,n),up=base;
   if(os)up=os->processSamplesUp(base);
   for(size_t c=0;c<up.getNumChannels();++c){
    auto* v=up.getChannelPointer(c);
    for(size_t i=0;i<up.getNumSamples();++i){
     if(mode==0)v[i]=(float)ExactCell::solve(v[i],FetCell::gate(1.).u,.25,.1).y;
     else if(mode==1)v[i]=(float)states[c].process(v[i],settings,lut);
     else v[i]=(float)states[c].process<false,false>(v[i],settings,lut);
    }
   }
   if(os)os->processSamplesDown(base);
   duration+=std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-begin).count();
   for(int i=0;i<n;++i)if(start+i>=warm)result.push_back(buffer.getSample(0,i));
  }
  data.write(reinterpret_cast<char*>(result.data()),result.size()*sizeof(float));
  std::cout<<filter<<","<<factor<<","<<mode<<","<<signal<<","<<(os?os->getLatencyInSamples():0)<<","<<duration/total<<","<<states[0].gr<<","<<(states[0].stats.exhausted+states[1].stats.exhausted)<<","<<(states[0].stats.forward+states[1].stats.forward)<<","<<(states[0].stats.causal+states[1].stats.causal)<<"\n";
 }
}
