#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
using namespace juce;
static String U(const char* s) { return String::fromUTF8(s); }

struct Def { const char* id; const char* name; float lo, hi, def; };
enum { INT, DEPTH, SPACE, DENS, TEX, REV, DLY, ECHO, MODU, WIDTH, CLAR, PRES, MIX, NK,
       IN = NK, OUT, DTIME, HP, LP, EQF, EQG, ON1, ON2, ON3, ON4, LV1, LV2, LV3, LV4, T1, T2, T3, T4, NP };
static const Def D[NP] = {
 {"int","Intensidad",0,100,85},{"depth","Profundidad",0,100,70},{"space","Espacialidad",0,100,70},{"dens","Densidad",0,100,55},
 {"tex","Textura",0,100,60},{"rev","Reverb",0,100,45},{"dly","Delay",0,100,30},{"echo","Echo",0,100,20},{"mod","Modulación",0,100,35},
 {"width","Amplitud",0,100,70},{"clar","Claridad",0,100,70},{"pres","Presencia",0,100,45},{"mix","Dry/Wet",0,100,60},
 {"in","Entrada dB",-24,12,0},{"out","Salida dB",-24,12,0},{"dtime","Delay ms",60,900,340},{"hp","Pasa altos Hz",20,500,90},
 {"lp","Pasa bajos Hz",2000,20000,14000},{"eqf","EQ Hz",100,10000,1200},{"eqg","EQ dB",-12,12,0},
 {"on1","Normal 1",0,1,1},{"on2","Normal 2",0,1,1},{"on3","Invertida 1",0,1,1},{"on4","Invertida 2",0,1,1},
 {"lv1","Nivel 1",0,100,70},{"lv2","Nivel 2",0,100,55},{"lv3","Nivel 3",0,100,30},{"lv4","Nivel 4",0,100,22},
 {"t1","Tiempo 1 ms",5,200,17},{"t2","Tiempo 2 ms",5,200,31},{"t3","Tiempo 3 ms",5,200,60},{"t4","Tiempo 4 ms",5,200,110}};

// Preset: the 13 knobs, then delay time and the two reversed layer levels
static const char* PN[8] = {"Voz Flotante","Profundidad Total","Textura Etérea","Espacio Infinito","Inmersión Total","Voz Densa Integrada","Voz Cristalina","Ambiente Astral"};
static const float PV[8][16] = {
 {85,70,70,55,60,45,30,20,35,70,70,45,60, 340,30,22},
 {90,95,70,70,45,55,25,20,25,65,60,35,65, 420,35,25},
 {85,60,75,55,95,55,35,20,60,85,65,45,65, 280,40,30},
 {90,70,95,45,65,85,50,45,35,95,60,40,70, 600,35,30},
 {85,90,85,80,80,70,60,35,45,90,75,50,70, 390,45,35},
 {80,70,45,95,50,30,20,10,25,50,75,55,60, 180,25,18},
 {60,35,55,30,45,30,20,10,20,65,95,80,40, 240,10,8},
 {95,80,90,60,90,80,55,50,70,100,50,35,75, 750,55,45}};

struct Ring {
  std::vector<float> b; int w = 0;
  void prepare(int n) { b.assign((size_t)n, 0.f); w = 0; }
  void push(float x) { b[(size_t)w] = x; if (++w == (int)b.size()) w = 0; }
  float read(float d) const { int n=(int)b.size(); float p=(float)w-1.f-jlimit(0.f,(float)n-3.f,d); if(p<0)p+=(float)n;
    int i=(int)p; float f=p-(float)i; i%=n; return b[(size_t)i]*(1-f)+b[(size_t)((i+1)%n)]*f; }
};

class Proc : public AudioProcessor {
public:
  AudioProcessorValueTreeState apvts;
  std::array<std::atomic<float>, 2048> scope {}; std::atomic<int> scopePos {0};
  std::atomic<float> meterIn {0}, meterOut {0};
  int preset = 0;
  Proc() : AudioProcessor(BusesProperties().withInput("In", AudioChannelSet::stereo()).withOutput("Out", AudioChannelSet::stereo())),
           apvts(*this, nullptr, "VFP", layout()) { for (int i=0;i<NP;++i) raw[i]=apvts.getRawParameterValue(D[i].id); }

  static AudioProcessorValueTreeState::ParameterLayout layout() {
    AudioProcessorValueTreeState::ParameterLayout l;
    for (int i=0;i<NP;++i) { auto& d=D[i]; ParameterID id{d.id,1};
      if (i>=ON1 && i<=ON4) l.add(std::make_unique<AudioParameterBool>(id,U(d.name),d.def>0.5f));
      else { NormalisableRange<float> r(d.lo,d.hi,0.1f); if(i==HP||i==LP||i==EQF) r.setSkewForCentre(std::sqrt(d.lo*d.hi));
             l.add(std::make_unique<AudioParameterFloat>(id,U(d.name),r,d.def)); } }
    return l;
  }
  void setParam(int i, float v) { auto* p=apvts.getParameter(D[i].id); p->beginChangeGesture(); p->setValueNotifyingHost(p->convertTo0to1(v)); p->endChangeGesture(); }
  void applyPreset(int n) { preset=n; for(int i=0;i<NP;++i) setParam(i, i<NK?PV[n][i]:D[i].def);
    setParam(DTIME,PV[n][13]); setParam(LV3,PV[n][14]); setParam(LV4,PV[n][15]); }

  bool isBusesLayoutSupported(const BusesLayout& l) const override {
    auto i=l.getMainInputChannelSet(), o=l.getMainOutputChannelSet();
    return (i==AudioChannelSet::mono()||i==AudioChannelSet::stereo()) && (o==AudioChannelSet::stereo()||(o==i));
  }
  void prepareToPlay(double s, int) override {
    sr=(float)s; int n=(int)(s*4.0);
    for (auto* r : {&voice,&dl[0],&dl[1],&ec[0],&ec[1]}) r->prepare(n);
    dsp::ProcessSpec spec{s,32,2}; chorus.prepare(spec); flanger.prepare(spec); phaser.prepare(spec);
    reverb.setSampleRate(s); reset();
  }
  void reset() override {
    for (auto* r : {&voice,&dl[0],&dl[1],&ec[0],&ec[1]}) std::fill(r->b.begin(), r->b.end(), 0.f);
    chorus.reset(); flanger.reset(); phaser.reset(); reverb.reset();
    for (auto& f : filt) for (auto& g : f) g.reset();
    for (int i=0;i<NP;++i) v[i]=raw[i]->load();
    for (auto& x:lay) x=0; env=0; limit=1; dsm=v[DTIME]*0.001f*sr; for(int k=0;k<4;++k){tsm[k]=v[T1+k]*0.001f*sr;} phase=0; grain[0]=grain[1]=0;
  }
  void releaseResources() override {}

  void processBlock(AudioBuffer<float>& buf, MidiBuffer&) override {
    ScopedNoDenormals nd;
    const int total=buf.getNumSamples(), nin=getTotalNumInputChannels(), nout=getTotalNumOutputChannels();
    float pkIn=0, pkOut=0;
    for (int start=0; start<total; start+=32) {
      const int n=jmin(32,total-start);
      const float c=1.f-std::exp(-(float)n/(0.03f*sr));
      for (int i=0;i<NP;++i) v[i]+=c*(raw[i]->load()-v[i]);
      auto P=[this](int i){ return v[i]*0.01f; };
      const float I=P(INT), depth=P(DEPTH)*I, space=P(SPACE), tex=P(TEX)*I, md=P(MODU)*I;
      for (int ch=0;ch<2;++ch) {
        filt[ch][0].setCoefficients(IIRCoefficients::makeHighPass(sr,v[HP]));
        filt[ch][1].setCoefficients(IIRCoefficients::makeLowPass(sr,jmin(v[LP],sr*0.45f)));
        filt[ch][2].setCoefficients(IIRCoefficients::makePeakFilter(sr,v[EQF],0.8,Decibels::decibelsToGain(v[EQG])));
        filt[ch][3].setCoefficients(IIRCoefficients::makeLowShelf(sr,220.0,0.7,Decibels::decibelsToGain(6.f*depth)));
        filt[ch][4].setCoefficients(IIRCoefficients::makePeakFilter(sr,3500.0,0.9,Decibels::decibelsToGain(7.f*P(PRES))));
      }
      chorus.setRate(0.35f); chorus.setDepth(0.15f+0.35f*tex); chorus.setCentreDelay(12); chorus.setFeedback(0); chorus.setMix(0.4f*tex);
      flanger.setRate(0.12f); flanger.setDepth(0.3f); flanger.setCentreDelay(2); flanger.setFeedback(0.35f); flanger.setMix(0.25f*md);
      phaser.setRate(0.18f); phaser.setDepth(0.5f); phaser.setCentreFrequency(900); phaser.setFeedback(0.2f); phaser.setMix(0.3f*tex);
      Reverb::Parameters rp; rp.roomSize=0.55f+0.43f*jmax(space,depth); rp.damping=0.25f+0.5f*depth; rp.width=1; rp.wetLevel=0.33f; rp.dryLevel=0; rp.freezeMode=0;
      reverb.setParameters(rp);
      const float gIn=Decibels::decibelsToGain(v[IN]), gOut=Decibels::decibelsToGain(v[OUT]);
      float dry[2][32], wet[2][32], rv[2][32];

      for (int s=0;s<n;++s) {
        float x[2];
        for (int ch=0;ch<2;++ch) { x[ch]=buf.getSample(jmin(ch,nin-1),start+s)*gIn; dry[ch][s]=x[ch]; pkIn=jmax(pkIn,std::abs(x[ch])); }
        voice.push(filt[0][0].processSingleSampleRaw(0.5f*(x[0]+x[1])));
        phase+=1.f/sr; if(phase>=1000.f) phase-=1000.f;
        float L=0,R=0;
        for (int k=0;k<4;++k) {
          tsm[k]+=0.0005f*(v[T1+k]*0.001f*sr-tsm[k]);
          float y=0;
          if (k<2) { // modulated delay = subtle pitch micro-variation
            float lfo=std::sin(MathConstants<float>::twoPi*phase*(k?0.47f:0.31f)+(float)k*2.f);
            y=voice.read(tsm[k]+(0.0004f+0.0022f*md)*sr*(1.f+lfo));
          } else {   // reversed voice: two overlapping grains read backwards
            const float len=(k==2?0.35f:0.55f)*sr; float& g=grain[k-2]; g+=1.f; if(g>=len) g-=len;
            for (int h=0;h<2;++h) { float p=std::fmod(g+(float)h*0.5f*len,len);
              y+=voice.read(tsm[k]+2.f*p)*(0.5f-0.5f*std::cos(MathConstants<float>::twoPi*p/len)); }
          }
          const float cut[4]={7000,4500,3000,2000}, pan[4]={0.15f,0.85f,0.3f,0.7f}, rate[4]={0.13f,0.17f,0.09f,0.11f};
          lay[k]+=(1.f-std::exp(-MathConstants<float>::twoPi*cut[k]*(1.f-0.4f*depth)/sr))*(y-lay[k]);
          const float am=1.f-0.35f*md*(0.5f+0.5f*std::sin(MathConstants<float>::twoPi*phase*rate[k]+(float)k));
          const float z=lay[k]*am*v[LV1+k]*0.01f*v[ON1+k]*I;
          const float pp=0.5f+(pan[k]-0.5f)*space;
          L+=z*(1.f-pp)*1.4f; R+=z*pp*1.4f;
        }
        dsm+=0.0002f*(v[DTIME]*0.001f*sr-dsm);
        const float a=dl[0].read(dsm), b=dl[1].read(dsm*1.01f);
        dl[0].push(voice.read(0)+b*0.42f); dl[1].push(a*0.42f);
        L+=a*P(DLY)*I; R+=b*P(DLY)*I;
        const float e0=ec[0].read(dsm*1.5f), e1=ec[1].read(dsm*1.75f);
        ec[0].push(voice.read(0)*0.7f+e0*0.35f); ec[1].push(voice.read(0)*0.7f+e1*0.3f);
        L+=e0*P(ECHO)*I*0.8f; R+=e1*P(ECHO)*I*0.8f;
        const float drive=1.f+3.f*P(DENS)*I;  // density: soft saturation glues the layers
        wet[0][s]=rv[0][s]=std::tanh(L*drive)/std::sqrt(drive);
        wet[1][s]=rv[1][s]=std::tanh(R*drive)/std::sqrt(drive);
      }
      float* wp[2]={wet[0],wet[1]}; dsp::AudioBlock<float> block(wp,2,(size_t)n); dsp::ProcessContextReplacing<float> ctx(block);
      chorus.process(ctx); flanger.process(ctx); phaser.process(ctx);
      for (int s=0;s<n;++s) { rv[0][s]=wet[0][s]+dry[0][s]*0.5f; rv[1][s]=wet[1][s]+dry[1][s]*0.5f; }
      reverb.processStereo(rv[0],rv[1],n);

      const float mix=P(MIX), dg=std::cos(mix*MathConstants<float>::halfPi), wg=std::sin(mix*MathConstants<float>::halfPi);
      for (int s=0;s<n;++s) {
        const float m0=0.5f*std::abs(dry[0][s]+dry[1][s]);
        env+=(m0>env?0.01f:0.0002f)*(m0-env);
        const float duck=1.f-P(CLAR)*jmin(0.6f,env*4.f);  // clarity: the voice pushes the ambience back
        float w[2], o[2];
        for (int ch=0;ch<2;++ch) { w[ch]=(wet[ch][s]+rv[ch][s]*P(REV)*I*1.6f)*duck;
          for (int f=1;f<4;++f) w[ch]=filt[ch][f].processSingleSampleRaw(w[ch]); }
        const float mid=0.5f*(w[0]+w[1]), side=0.5f*(w[0]-w[1])*P(WIDTH)*2.f;
        w[0]=mid+side; w[1]=mid-side;
        for (int ch=0;ch<2;++ch) o[ch]=(filt[ch][4].processSingleSampleRaw(dry[ch][s])*dg+w[ch]*wg)*gOut;
        if (nout==1) o[0]=o[1]=0.5f*(o[0]+o[1]);
        // zero-latency safety limiter, -0.3 dBFS ceiling
        const float peak=jmax(std::abs(o[0]),std::abs(o[1])), target=peak>0.966f?0.966f/peak:1.f;
        limit=target<limit?target:limit+(target-limit)*(1.f-std::exp(-1.f/(0.1f*sr)));
        for (int ch=0;ch<nout;++ch) buf.setSample(ch,start+s,o[ch]*limit);
        pkOut=jmax(pkOut,peak*limit);
        int pos=scopePos.load(std::memory_order_relaxed); scope[(size_t)pos].store(o[0]*limit,std::memory_order_relaxed); scopePos.store((pos+1)&2047,std::memory_order_relaxed);
      }
    }
    meterIn=pkIn; meterOut=pkOut;
  }

  AudioProcessorEditor* createEditor() override;
  bool hasEditor() const override { return true; }
  const String getName() const override { return "Voz Flotante Profundo"; }
  bool acceptsMidi() const override { return false; }
  bool producesMidi() const override { return false; }
  double getTailLengthSeconds() const override { return 10.0; }
  int getNumPrograms() override { return 1; }
  int getCurrentProgram() override { return 0; }
  void setCurrentProgram(int) override {}
  const String getProgramName(int) override { return {}; }
  void changeProgramName(int, const String&) override {}
  String stateXml() { auto t=apvts.copyState(); t.setProperty("preset",preset,nullptr); return t.toXmlString(); }
  bool loadXml(const String& s) { auto x=parseXML(s); if(!x||!x->hasTagName("VFP")) return false;
    preset=x->getIntAttribute("preset"); apvts.replaceState(ValueTree::fromXml(*x)); return true; }
  void getStateInformation(MemoryBlock& m) override { auto s=stateXml(); m.replaceAll(s.toRawUTF8(), s.getNumBytesAsUTF8()); }
  void setStateInformation(const void* d, int n) override { loadXml(String::fromUTF8((const char*)d,n)); }
private:
  std::atomic<float>* raw[NP] {}; float v[NP] {}; float sr=48000, env=0, limit=1, dsm=0, phase=0, lay[4] {}, tsm[4] {}, grain[2] {};
  Ring voice, dl[2], ec[2]; dsp::Chorus<float> chorus, flanger; dsp::Phaser<float> phaser; Reverb reverb; IIRFilter filt[2][5];
};

struct Look : LookAndFeel_V4 {
  Look() { setColour(Slider::textBoxOutlineColourId,Colours::transparentBlack); setColour(ComboBox::backgroundColourId,Colour(0xff0d0b24));
    setColour(TextButton::buttonColourId,Colour(0xff17133a)); setColour(PopupMenu::backgroundColourId,Colour(0xff0d0b24)); }
  void drawRotarySlider(Graphics& g,int x,int y,int w,int h,float pos,float a0,float a1,Slider&) override {
    auto r=Rectangle<int>(x,y,w,h).toFloat().reduced(7); float rad=jmin(r.getWidth(),r.getHeight())*0.5f, end=a0+pos*(a1-a0); auto c=r.getCentre();
    g.setGradientFill({Colour(0xff201a4a),c.x,c.y-rad,Colour(0xff08071a),c.x,c.y+rad,false}); g.fillEllipse(Rectangle<float>(rad*1.6f,rad*1.6f).withCentre(c));
    Path bg,val; bg.addCentredArc(c.x,c.y,rad,rad,0,a0,a1,true); val.addCentredArc(c.x,c.y,rad,rad,0,a0,end,true);
    g.setColour(Colour(0xff25214d)); g.strokePath(bg,PathStrokeType(4));
    Colour col=Colour(0xff8b5cff).interpolatedWith(Colour(0xff28d7ff),pos);
    g.setColour(col.withAlpha(0.25f)); g.strokePath(val,PathStrokeType(11)); g.setColour(col); g.strokePath(val,PathStrokeType(4));
    g.setColour(Colours::white); g.drawLine({c.getPointOnCircumference(rad*0.4f,end),c.getPointOnCircumference(rad*0.72f,end)},2.5f);
  }
};

class Panel : public Component, private Timer {
public:
  Panel(Proc& pr) : p(pr) {
    for (int i=0;i<NP;++i) {
      if (i>=ON1&&i<=ON4) { auto& t=tog[i-ON1]; t.setButtonText(U(D[i].name)); addAndMakeVisible(t);
        ba.add(new AudioProcessorValueTreeState::ButtonAttachment(p.apvts,D[i].id,t)); continue; }
      auto& s=sl[i]; s.setSliderStyle(Slider::RotaryHorizontalVerticalDrag); s.setTextBoxStyle(Slider::TextBoxBelow,false,70,16); addAndMakeVisible(s);
      sa.add(new AudioProcessorValueTreeState::SliderAttachment(p.apvts,D[i].id,s));
      auto& l=lb[i]; l.setText(U(D[i].name),dontSendNotification); l.setJustificationType(Justification::centred); l.setFont(FontOptions(13.f)); addAndMakeVisible(l);
    }
    for (int i=0;i<8;++i) box.addItem(U(PN[i]),i+1);
    box.setSelectedId(p.preset+1,dontSendNotification); box.onChange=[this]{ p.applyPreset(box.getSelectedId()-1); };
    for (auto* c : std::initializer_list<Component*>{&box,&save,&load,&rst}) addAndMakeVisible(c);
    rst.onClick=[this]{ p.applyPreset(jmax(0,box.getSelectedId()-1)); };
    save.onClick=[this]{ pick(true); }; load.onClick=[this]{ pick(false); };
    box.setBounds(520,18,200,32); save.setBounds(732,18,80,32); load.setBounds(820,18,80,32); rst.setBounds(908,18,72,32);
    auto place=[this](int i,int x,int y,int w,int h){ lb[i].setBounds(x,y,w,18); sl[i].setBounds(x,y+18,w,h); };
    for (int i=0;i<NK;++i) place(i,20+(i%7)*137,i<7?270:385,137,90);
    place(MIX,842,385,137,90);
    const int extra[]={IN,OUT,DTIME,HP,LP,EQF,EQG};
    for (int k=0;k<7;++k) place(extra[k],20+k*137,500,137,70);
    for (int k=0;k<4;++k) { int x=20+k*245; tog[k].setBounds(x,590,110,24);
      for (int j=0;j<2;++j) { auto& s=sl[(j?T1:LV1)+k]; lb[(j?T1:LV1)+k].setVisible(false); s.setBounds(x+108+j*66,580,64,66); } }
    startTimerHz(30);
  }
  void paint(Graphics& g) override {
    g.fillAll(Colour(0xff07061a));
    g.setColour(Colours::white); g.setFont(FontOptions(24.f,Font::bold)); g.drawText("Voz Flotante Profundo",20,10,450,28,Justification::left);
    g.setColour(Colour(0xffa9a3e0)); g.setFont(FontOptions(15.f)); g.drawText(U("Textura Etérea"),20,38,300,20,Justification::left);
    for (auto r : {Rectangle<int>(12,66,976,192),Rectangle<int>(12,264,976,226),Rectangle<int>(12,494,976,78),Rectangle<int>(12,576,976,72)}) {
      g.setColour(Colour(0xff0e0c28)); g.fillRoundedRectangle(r.toFloat(),9); g.setColour(Colour(0xff34296f)); g.drawRoundedRectangle(r.toFloat(),9,1); }
    // depth / space: rings grow with Espacialidad, glow with Profundidad
    const float dp=(float)sl[DEPTH].getValue()*0.01f, sp=(float)sl[SPACE].getValue()*0.01f;
    for (int i=1;i<=7;++i) { float w=(float)i*(14.f+18.f*sp); g.setColour(Colour(0xff3d7bff).withAlpha((0.15f+0.6f*dp)/(float)i+0.04f));
      g.drawEllipse(Rectangle<float>(w*2,w*(1.3f-0.6f*dp)).withCentre({150.f,162.f}),1.5f); }
    Path path; path.startNewSubPath(300,250);
    for (int i=0;i<128;++i) path.lineTo(300.f+(float)i*5.f,250.f-bars[i]*175.f);
    path.lineTo(935,250); path.closeSubPath();
    g.setGradientFill({Colour(0xcc28d7ff),300,75,Colour(0x228b5cff),300,250,false}); g.fillPath(path);
    for (int m=0;m<2;++m) { float h=jlimit(0.f,1.f,(Decibels::gainToDecibels(lv[m])+60.f)/60.f)*175.f;
      g.setColour(Colour(0xff1c1940)); g.fillRect(950+m*15,75,10,175); g.setColour(Colour(0xff55ff9a)); g.fillRect(950.f+(float)m*15.f,250.f-h,10.f,h); }
  }
private:
  void timerCallback() override {
    int pos=p.scopePos.load();
    for (int i=0;i<2048;++i) data[i]=p.scope[(size_t)((pos+i)&2047)].load();
    std::fill(data+2048,data+4096,0.f); win.multiplyWithWindowingTable(data,2048); fft.performFrequencyOnlyForwardTransform(data);
    for (int i=0;i<128;++i) { int bin=(int)std::pow(1000.f,(float)i/127.f);
      float val=jlimit(0.f,1.f,(Decibels::gainToDecibels(data[bin]/512.f)+80.f)/80.f); bars[i]=jmax(val,bars[i]*0.85f); }
    lv[0]=jmax(p.meterIn.exchange(0),lv[0]*0.85f); lv[1]=jmax(p.meterOut.exchange(0),lv[1]*0.85f);
    if (box.getSelectedId()!=p.preset+1) box.setSelectedId(p.preset+1,dontSendNotification);
    repaint(0,66,1000,192);
  }
  void pick(bool saving) {
    chooser=std::make_unique<FileChooser>(saving?"Guardar preset":"Cargar preset",File::getSpecialLocation(File::userDocumentsDirectory),"*.vfp");
    int flags=saving?FileBrowserComponent::saveMode|FileBrowserComponent::warnAboutOverwriting:FileBrowserComponent::openMode;
    chooser->launchAsync(flags|FileBrowserComponent::canSelectFiles,[safe=SafePointer<Panel>(this),saving](const FileChooser& fc){
      auto f=fc.getResult(); if(safe==nullptr||f==File()) return;
      bool ok=saving?f.withFileExtension("vfp").replaceWithText(safe->p.stateXml()):safe->p.loadXml(f.loadFileAsString());
      if(!ok) AlertWindow::showMessageBoxAsync(MessageBoxIconType::WarningIcon,"Preset","No se pudo completar. Revisa el archivo.");
    });
  }
  Proc& p; Slider sl[NP]; Label lb[NP]; ToggleButton tog[4]; ComboBox box; TextButton save{"Guardar"},load{"Cargar"},rst{"Reset"};
  OwnedArray<AudioProcessorValueTreeState::SliderAttachment> sa; OwnedArray<AudioProcessorValueTreeState::ButtonAttachment> ba;
  std::unique_ptr<FileChooser> chooser; dsp::FFT fft{11}; dsp::WindowingFunction<float> win{2048,dsp::WindowingFunction<float>::hann};
  float data[4096] {}, bars[128] {}, lv[2] {};
};

class Editor : public AudioProcessorEditor {
public:
  Editor(Proc& p) : AudioProcessorEditor(p), panel(p) {
    setLookAndFeel(&look); addAndMakeVisible(panel); panel.setSize(1000,660);
    setResizable(true,true); setResizeLimits(750,495,1500,990); getConstrainer()->setFixedAspectRatio(1000.0/660.0); setSize(1000,660);
  }
  ~Editor() override { setLookAndFeel(nullptr); }
  void resized() override { panel.setTransform(AffineTransform::scale((float)getWidth()/1000.f)); }
private:
  Look look; Panel panel;
};
AudioProcessorEditor* Proc::createEditor() { return new Editor(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Proc(); }
