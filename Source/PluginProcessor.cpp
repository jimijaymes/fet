#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>
namespace {
float db(float d){return juce::Decibels::decibelsToGain(d);}
float pole(float hz,double sr){return std::exp(-2.f*juce::MathConstants<float>::pi*hz/(float)sr);}
float tc(float sec,double sr){return std::exp(-1.f/juce::jmax(1.f,sec*(float)sr));}
float kneeGain(float over,float ratio,float width){
 const float slope=1.f-1.f/ratio;
 if(width<=0.f)return slope*juce::jmax(0.f,over);
 if(over<=-width*.5f)return 0.f;
 if(over>=width*.5f)return slope*over;
 const float v=over+width*.5f;
 return slope*v*v/(2.f*width);
}
}
juce::AudioProcessorValueTreeState::ParameterLayout FETProcessor::layout(){
 using F=juce::AudioParameterFloat;using C=juce::AudioParameterChoice;using B=juce::AudioParameterBool;
 juce::AudioProcessorValueTreeState::ParameterLayout p;
 auto f=[&](const char* id,const char* name,float lo,float hi,float def){p.add(std::make_unique<F>(juce::ParameterID{id,1},name,juce::NormalisableRange<float>(lo,hi,.1f),def));};
 f("input","Input (dB)",-24,24,0);f("output","Output (dB)",-24,24,0);f("drive","FET Drive (%)",0,100,50);f("mix","Mix (%)",0,100,100);
 f("attack","Attack (clockwise faster)",0,100,50);f("release","Release (clockwise faster)",0,100,55);
 p.add(std::make_unique<C>(juce::ParameterID{"revision",1},"Revision",juce::StringArray{"Rev A","Rev F","Rev G"},1));
 p.add(std::make_unique<C>(juce::ParameterID{"ratio",1},"Ratio",juce::StringArray{"4:1","8:1","12:1","20:1","ALL BUTTONS IN"},0));
 p.add(std::make_unique<C>(juce::ParameterID{"timing",1},"Timing",juce::StringArray{"1176 Classic","Extended"},0));
 p.add(std::make_unique<C>(juce::ParameterID{"knee",1},"Knee",juce::StringArray{"1176-style","LA-2A-inspired","SSL G Bus-inspired"},0));
 p.add(std::make_unique<B>(juce::ParameterID{"clean",1},"Clean (bypass harmonic modelling)",false));
 p.add(std::make_unique<B>(juce::ParameterID{"linkIron",1},"Link input/output circuits to revision",true));
 p.add(std::make_unique<C>(juce::ParameterID{"inputIron",1},"Input Stage",juce::StringArray{"Rev A Peerless-style","Rev F UTC-style","Rev G Differential","Bypass"},1));
 p.add(std::make_unique<C>(juce::ParameterID{"outputIron",1},"Output Stage",juce::StringArray{"Rev A UA-5002-style","Rev F B11148-style","Rev G B11148-style","Bypass"},1));
 f("scHPF","Sidechain HPF (Hz)",20,400,20);
 f("scFreq","Sidechain Parametric Frequency (Hz)",50,12000,1000);
 f("scGain","Sidechain Parametric Gain (dB)",-18,18,0);
 f("scQ","Sidechain Parametric Q",.2,8,1);
 p.add(std::make_unique<C>(juce::ParameterID{"oversampling",1},"Oversampling",juce::StringArray{"Off (1x)","2x","4x","8x"},2));
 return p;
}
FETProcessor::FETProcessor():AudioProcessor(BusesProperties().withInput("Input",juce::AudioChannelSet::stereo(),true).withOutput("Output",juce::AudioChannelSet::stereo(),true)),parameters(*this,nullptr,"STATE",layout()){}
void FETProcessor::prepareToPlay(double sr,int maxBlock){
 sampleRate=sr;states={};blockSize=juce::jmax(1,maxBlock);
 const double ratios[]={4.,8.,12.,20.},widths[]={5.,14.,9.};
 for(int r=0;r<4;++r)for(int w=0;w<3;++w)fetTables[(size_t)(r*3+w)].prepare(ratios[r],widths[w]);
 stageBuffer.setSize(2,blockSize);matchedDryBuffer.setSize(2,blockSize);writePosition=0;activeOversampling=-1;fixedLatency=0;
 for(int i=0;i<3;++i){
  auto& os=oversamplers[(size_t)i];
  os=std::make_unique<juce::dsp::Oversampling<float>>(2,(size_t)(i+1),juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR,true,true);
  os->initProcessing((size_t)blockSize);os->reset();
  auto& dryOS=dryOversamplers[(size_t)i];
  dryOS=std::make_unique<juce::dsp::Oversampling<float>>(2,(size_t)(i+1),juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR,true,true);
  dryOS->initProcessing((size_t)blockSize);dryOS->reset();
  fixedLatency=juce::jmax(fixedLatency,(int)std::round(os->getLatencyInSamples()));
 }
 for(auto& v:dryDelay)v.assign((size_t)fixedLatency+1,0.f);
 for(auto& v:wetDelay)v.assign((size_t)fixedLatency+1,0.f);
 setLatencySamples(fixedLatency);
}
void FETProcessor::processBlock(juce::AudioBuffer<float>& buffer,juce::MidiBuffer&){
 juce::ScopedNoDenormals noDenormals;
 const int n=buffer.getNumSamples(),channels=juce::jmin(2,buffer.getNumChannels());
 if(n<=0||channels<=0)return;
 const auto v=[&](const char* id){return parameters.getRawParameterValue(id)->load(std::memory_order_relaxed);};
 const float in=db(v("input")),out=db(v("output")),mix=v("mix")*.01f;
 const int choice=juce::jlimit(0,3,(int)v("oversampling")),factor=1<<choice;
 auto* os=choice?oversamplers[(size_t)(choice-1)].get():nullptr;
 auto* dryOS=choice?dryOversamplers[(size_t)(choice-1)].get():nullptr;
 if(activeOversampling!=choice){if(os)os->reset();if(dryOS)dryOS->reset();activeOversampling=choice;}
 const int delay=os?(int)std::round(os->getLatencyInSamples()):0;
 const int pad=fixedLatency-delay,ringSize=(int)dryDelay[0].size();
 const double hostRate=sampleRate;
 double total=0.;
 for(int offset=0;offset<n;offset+=blockSize){
  const int count=juce::jmin(blockSize,n-offset);
  for(int c=0;c<2;++c){
   if(c<channels)stageBuffer.copyFrom(c,0,buffer,c,offset,count);
   else stageBuffer.clear(c,0,count);
  }
  if(dryOS){
   for(int c=0;c<2;++c)matchedDryBuffer.copyFrom(c,0,stageBuffer,c,0,count);
   auto dryBlock=juce::dsp::AudioBlock<float>(matchedDryBuffer).getSubBlock(0,(size_t)count);
   dryOS->processSamplesUp(dryBlock);dryOS->processSamplesDown(dryBlock);
  }
  auto base=juce::dsp::AudioBlock<float>(stageBuffer).getSubBlock(0,(size_t)count),up=base;
  if(os)up=os->processSamplesUp(base);
  float* ptrs[2]={up.getChannelPointer(0),up.getChannelPointer(1)};
  juce::AudioBuffer<float> chunk(ptrs,channels,(int)up.getNumSamples());
  sampleRate=hostRate*factor;
  total+=processWet(chunk,(int)up.getNumSamples())*count;
  sampleRate=hostRate;
  if(os)os->processSamplesDown(base);
  for(int c=0;c<channels;++c){
   auto* dest=buffer.getWritePointer(c,offset);const auto* src=stageBuffer.getReadPointer(c);
   auto& dr=dryDelay[(size_t)c];auto& wr=wetDelay[(size_t)c];
   for(int i=0;i<count;++i){
    const int w=(writePosition+i)%ringSize;
    const float d=(dryOS?matchedDryBuffer.getSample(c,i):dest[i])*in,wet=src[i];
    dr[(size_t)w]=d;wr[(size_t)w]=wet;
    const float dry=dr[(size_t)((w+ringSize-pad)%ringSize)];
    const float aligned=wr[(size_t)((w+ringSize-pad)%ringSize)];
    dest[i]=(aligned*mix+dry*(1.f-mix))*out;
   }
  }
  writePosition=(writePosition+count)%ringSize;
 }
 for(int c=channels;c<buffer.getNumChannels();++c)buffer.clear(c,0,n);
 gainReduction.store((float)(total/n),std::memory_order_relaxed);
}
float FETProcessor::processWet(juce::AudioBuffer<float>& buffer,int n){
 const int channels=juce::jmin(2,buffer.getNumChannels());
 const auto v=[&](const char* id)->float{return parameters.getRawParameterValue(id)->load(std::memory_order_relaxed);};
 const float input=db(v("input")),drive=v("drive")*.01f;
 const int revision=juce::jlimit(0,2,(int)v("revision"));
 const int ratioChoice=juce::jlimit(0,4,(int)v("ratio"));
 const bool allButtons=ratioChoice==4;
 const float ratios[4]={4,8,12,20};
 // All-buttons mode deliberately has its own nonlinear transfer curve,
 // not a fictitious 36:1 or other fixed ratio.
 const float ratio=ratios[allButtons?3:ratioChoice];
 const bool extended=v("timing")>.5f,clean=v("clean")>.5f,linked=v("linkIron")>.5f;
 const int inModel=linked?revision:juce::jlimit(0,3,(int)v("inputIron"));
 const int outModel=linked?revision:juce::jlimit(0,3,(int)v("outputIron"));
 const float attackPosition=v("attack")*.01f,releasePosition=v("release")*.01f;
 const float slowAttack=extended?.030f:.0008f,fastRelease=extended?.025f:.050f,slowRelease=extended?1.650f:1.100f;
 const float ac=tc(slowAttack*std::pow(.000020f/slowAttack,attackPosition),sampleRate);
 const float rc=tc(fastRelease*std::pow(slowRelease/fastRelease,1.f-releasePosition),sampleRate);
 const float width=(int)v("knee")==0?5.f:((int)v("knee")==1?14.f:9.f);
 const float scHPF=v("scHPF"),scFreq=v("scFreq"),scGain=v("scGain"),scQ=v("scQ");
 const float hpAlpha=1.f/(1.f+2.f*juce::MathConstants<float>::pi*scHPF/(float)sampleRate);
 // Stable state-variable sidechain bell filter, detector-only (audio path unaffected).
 const float g=std::tan(juce::MathConstants<float>::pi*juce::jmin(scFreq,(float)sampleRate*.45f)/(float)sampleRate);
 const float q=juce::jmax(.2f,scQ),r=1.f/q;
 const float bell=db(scGain)-1.f;
 // Drive is a colour-only offset. 50% is unity/neutral; detector and gain reduction are independent.
 const float colourDb=(drive-.5f)*24.f;
 const float colourGain=db(colourDb);
 // Generic trial: deliberately same pad and compensation for all revisions.
 const bool physical=!allButtons&&!clean;
 const auto& table=fetTables[(size_t)(juce::jmin(3,ratioChoice)*3+(int)v("knee"))];
 const auto circuit=studio_fet::Settings::make(sampleRate,ratio,width,
  slowAttack*std::pow(.000020f/slowAttack,attackPosition),
  fastRelease*std::pow(slowRelease/fastRelease,1.f-releasePosition),
  scHPF,scFreq,q,scGain,.25,.01);
 const float makeupRise=tc(.18f,sampleRate),makeupFall=tc(.50f,sampleRate);
 const float hp[]={0,22,12,24,9,28,14,18},lp[]={0,19000,17500,21000,22000,15500,18500,19500};
 float lowPoles[8],highPoles[8],leakPoles[8];
 for(int j=0;j<8;++j){lowPoles[j]=pole(hp[j],sampleRate);highPoles[j]=pole(lp[j],sampleRate);leakPoles[j]=pole(hp[j]*.55f,sampleRate);}
 const float inputLowPole=pole(110,sampleRate),inputFluxPole=pole(35,sampleRate),inputHighPole=pole(12000,sampleRate);
 const float outputLowPole=pole(155,sampleRate),outputFluxPole=pole(43,sampleRate),outputHighPole=pole(12500,sampleRate);
 const float ampPole=pole(8500,sampleRate),biasPole=pole(24,sampleRate);
 float totalGR=0;
 for(int c=0;c<channels;++c){
  auto& s=states[(size_t)c];auto* samples=buffer.getWritePointer(c);
  if(s.feedbackActive!=physical){
   if(physical){s.feedback={};s.feedback.env=s.env*db(-s.lastGR);}
   else{s.env=(float)s.feedback.env*db(s.lastGR);s.scHPx=s.scHPy=s.scLow=s.scBand=0.f;}
   s.feedbackActive=physical;
  }
  for(int i=0;i<n;++i){
   const float dry=samples[i]*input;
   const float hot=dry;
   float coloured=hot;
   const float driven=hot*colourGain;
   // Ported from Saturator's transformer model: separate core low/high
   // memory, leaky flux integration, magnetic nonlinear branch and
   // independently normalised amplifier branch. Rev G is transformerless.
   const auto transformer=[&](float x,int model,bool outputStage)->float {
    if(model==0)return x;
    const float asym[]={0,.035f,.085f,.075f,.045f,.02f,.095f,.045f};
    const float magnetDrive[]={0,.65f,1.1f,.8f,1.3f,.7f,1.35f,1.0f};
    const float amplifierDrive[]={0,.25f,.9f,.8f,1.1f,.2f,1.0f,1.15f};
    float& low=outputStage?s.outputCoreLow:s.inputCoreLow;
    float& high=outputStage?s.outputCoreHigh:s.inputCoreHigh;
    float& flux=outputStage?s.outputFlux:s.inputFlux;
    const float lowPole=lowPoles[model];
    const float highPole=highPoles[model];
    low=lowPole*low+(1.f-lowPole)*x;
    high=highPole*high+(1.f-highPole)*x;
    const float ac=x-low;
    const float leak=leakPoles[model];
    flux=leak*flux+(1.f-leak)*ac*(140.f/juce::jmax(10.f,hp[model]));
    // Neutral FET Drive is equivalent to unity drive in Saturator.
    const float stageDrive=colourGain;
    // Rev A has the more coloured early input/output voicing; F/G share
    // the later output iron but G omits input iron entirely.
    const float character=outputStage?(model==6?.72f:.48f):(revision==0?.70f:.42f);
    const float magneticField=flux*magnetDrive[model]*stageDrive*.22f;
    const float coreDist=(std::tanh(magneticField)-magneticField)*(.04f+.15f*character);
    const float ampGain=stageDrive*(.65f+amplifierDrive[model]*character);
    const float ampBias=asym[model];
    const float ampY=(std::tanh(x*ampGain+ampBias)-std::tanh(ampBias))/juce::jmax(.1f,ampGain);
    const float ampBlend=.14f+.36f*character;
    const float topLoss=(x-high)*(.015f+.065f*character);
    return (1.f-ampBlend)*x+ampBlend*ampY+coreDist-topLoss;
   };
   if(!clean&&inModel!=3){
    if(inModel==2){
     // Rev G: differential transformerless input, no magnetic core.
     // A lightly nonlinear differential amplifier, not a hard clipper.
     const float gDrive=colourGain;
     const float z=hot*gDrive;
     coloured=.94f*hot+.06f*std::tanh(z)/juce::jmax(.1f,gDrive);
    }else coloured=transformer(hot,5,false);
   }
   float gr=0.f;
   if(physical){
    coloured=(float)s.feedback.process(coloured,circuit,table);gr=(float)s.feedback.gr;
   }else{
   float detected=hpAlpha*(s.scHPy+coloured-s.scHPx);
   s.scHPx=coloured;s.scHPy=detected;
   // TPT state-variable band-pass for the sidechain parametric bell.
   const float a1=1.f/(1.f+g*(g+r));
   const float hp=(detected-(r+g)*s.scBand-s.scLow)*a1;
   const float bp=g*hp+s.scBand;
   const float lp=g*bp+s.scLow;
   s.scBand=g*hp+bp;s.scLow=g*bp+lp;
   detected+=bell*bp;
   const float mag=std::abs(detected);
   const float k=mag>s.env?ac:rc;
   s.env=k*s.env+(1.f-k)*mag;
   const float level=juce::Decibels::gainToDecibels(juce::jmax(s.env,1e-8f),-160.f);
   gr=kneeGain(level+18.f,ratio,width);
   if(allButtons){
    // Inspired by the 1176 all-ratios-in interaction: irregular knee,
    // stronger gain reduction and additional envelope-dependent movement.
    const float over=level+18.f;
    const float push=juce::jmax(0.f,over);
    gr=kneeGain(over,12.f,11.f)+.20f*push*push/(12.f+push);
    gr=juce::jlimit(0.f,48.f,gr);
   }
   coloured*=db(-gr);
   }
   totalGR+=gr;s.lastGR=gr;
   if(!clean){
    // Rev F and G share the later push-pull Class AB output topology.
    // Rev G differs primarily in its transformerless differential input.
    // Hardware-style ordering: input level sets detector and input-stage
    // saturation; FET attenuation then determines the actual signal feeding
    // the output amplifier and transformer. No makeup/recovery is inserted
    // before these nonlinear stages. FET Drive remains colour-only.
    const float ampDrive=(revision==0?1.9f:1.4f)*(allButtons?1.35f:1.f)*colourGain;
    const float ampBias=revision==0?.095f:(revision==1?.035f:.020f);
    s.ampBias=biasPole*s.ampBias+(1-biasPole)*std::abs(coloured);
    const float bias=ampBias*juce::jmax(0.f,drive-.5f)*2.f*s.ampBias;
    const float z=coloured*ampDrive+bias;
    const float ampSaturated=(std::tanh(z)-std::tanh(bias))/juce::jmax(.01f,ampDrive);
    // The F/G push-pull amplifier is cleaner than the Rev A Class A circuit.
    // Preserve the linear path and mix only a small amount of nonlinear colour.
    const float ampColour=revision==0?1.f:.20f;
    coloured=coloured*(1.f-ampColour)+ampSaturated*ampColour;
    s.ampMemory=ampPole*s.ampMemory+(1-ampPole)*coloured;
    coloured-=(revision==0?.075f:.025f)*juce::jmax(0.f,drive-.5f)*2.f*(coloured-s.ampMemory);
    if(outModel!=3)
     coloured=transformer(coloured,outModel==0?6:7,true);
   }
   // Post-output-stage makeup only: cannot affect amplifier/transformer saturation.
   const float targetMakeup=juce::jlimit(0.f,9.f,gr*.65f);
   const float mc=targetMakeup>s.makeupDb?makeupRise:makeupFall;
   s.makeupDb=mc*s.makeupDb+(1.f-mc)*targetMakeup;
   const float postStageMakeup=db(s.makeupDb);
   const float wet=coloured*postStageMakeup;
   // Output trim is the final gain stage, after output transformer and makeup.
   samples[i]=wet;
  }
 }
 for(int c=channels;c<buffer.getNumChannels();++c)buffer.clear(c,0,n);
 return totalGR/juce::jmax(1,n*channels);
}
juce::AudioProcessorEditor* FETProcessor::createEditor(){return new FETEditor(*this);}
void FETProcessor::getStateInformation(juce::MemoryBlock& b){auto xml=parameters.copyState().createXml();copyXmlToBinary(*xml,b);}
void FETProcessor::setStateInformation(const void* data,int size){if(auto xml=getXmlFromBinary(data,size))if(xml->hasTagName(parameters.state.getType()))parameters.replaceState(juce::ValueTree::fromXml(*xml));}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){return new FETProcessor();}

