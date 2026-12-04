// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (c) 2026 JP-Pwned contributors
#include "JamJumProcess.h"
#include "JamJumTester.h"
#include "SpectrumAnalyzer.h"
#include <juce_gui_extra/juce_gui_extra.h>

namespace {
constexpr auto appName="JP-Pwned Tester";
class SpectrumPanel final:public juce::Component,private juce::Timer {
public:
  explicit SpectrumPanel(bool preview=false){
    setSize(1440,940);
    for(auto* button:{&listen,&connect,&demo,&lights,&save,&guide,&reset}){addAndMakeVisible(button);button->setColour(juce::TextButton::buttonColourId,juce::Colour(0xff27223e));button->setColour(juce::TextButton::textColourOffId,juce::Colour(0xfff0edff));}
    listen.setButtonText("LISTEN TO WINDOWS OUTPUT");connect.setButtonText("CONNECT INPUT");demo.setButtonText("DEMO SIGNAL");lights.setButtonText("START PAD LIGHTS");save.setButtonText("SAVE TEST LOG");
    listen.onClick=[this]{if(audio)audio->cancel();else audio=std::make_unique<drc::JamJumProcess>(false,true);};
    connect.onClick=[this]{if(pads)stopPads();else{pads=std::make_unique<drc::JamJumProcess>(true);pads->setRgbMode(rgbMode.getSelectedId()-1);previousCC={};lastDropped=0;lastReportedPackets=0;appendLog("Connecting input; pad lights remain OFF until START PAD LIGHTS.");}};
    demo.onClick=[this]{simulation=!simulation;demo.setToggleState(simulation,juce::dontSendNotification);};
    lights.onClick=[this]{if(output){stopPads();return;}if(pads&&pads->hasPreset()){output=true;appendLog("Pad lights ON / "+rgbMode.getText()+" / "+mode.getText());if(mode.getSelectedId()==3)sweep.start();}};
    save.onClick=[this]{saveLog();};
    guide.setButtonText("CONTROL GUIDE");guide.onClick=[this]{showGuide=!showGuide;log.setVisible(!showGuide);guide.setButtonText(showGuide?"SHOW MIDI LOG":"CONTROL GUIDE");repaint();};
    addAndMakeVisible(mode);mode.addItem("Pads: rainbow spectrum",1);mode.addItem("Pads: lower four knob columns",2);mode.addItem("Pads: RGB sweep / all three banks",3);
    mode.addItem("Pads: solid red",4);mode.addItem("Pads: solid green",5);mode.addItem("Pads: solid blue",6);mode.addItem("Pads: solid white",7);mode.setSelectedId(1);
    mode.onChange=[this]{sweep.stop();if(output&&mode.getSelectedId()==3)sweep.start();if(pads)pads->requestBank(-1);};
    addAndMakeVisible(rgbMode);rgbMode.addItem("RGB: individual pads",1);rgbMode.addItem("RGB: all-pad packet (trial)",2);rgbMode.setSelectedId(1);rgbMode.onChange=[this]{if(pads)pads->setRgbMode(rgbMode.getSelectedId()-1);appendLog(rgbMode.getText());};
    reset.setButtonText("RESET VISUALIZER LEVELS");reset.onClick=[this]{for(int b=0;b<3;++b){values[b*8]=75;values[b*8+1]=45;values[b*8+2]=3;values[b*8+3]=89;}syncKnobs();appendLog("Visualizer sensitivity/hue/brightness reset; controller settings unchanged.");};
    addAndMakeVisible(bank);bank.addItem("Follow PAD BANK button",1);for(int b=0;b<3;++b)bank.addItem("Select pad bank "+juce::String(b+1),b+2);bank.setSelectedId(1);
    addAndMakeVisible(log);log.setMultiLine(true);log.setReadOnly(true);log.setScrollbarsShown(true);log.setFont(juce::FontOptions("Consolas",14,juce::Font::plain));log.setColour(juce::TextEditor::backgroundColourId,juce::Colour(0xff101321));log.setColour(juce::TextEditor::textColourId,juce::Colour(0xffc8d8ec));log.setColour(juce::TextEditor::outlineColourId,juce::Colours::transparentBlack);
    for(int b=0;b<3;++b){values[b*8]=75;values[b*8+1]=45;values[b*8+2]=3;values[b*8+3]=89;}
    const std::array<juce::String,8> labels{"1 / SENSITIVITY","2 / FALLOFF","3 / RAINBOW HUE","4 / BRIGHTNESS","5 / COLUMN 1","6 / COLUMN 2","7 / COLUMN 3","8 / COLUMN 4"};
    for(int i=0;i<8;++i){
      addAndMakeVisible(controls[i]);addAndMakeVisible(names[i]);names[i].setText(labels[i],juce::dontSendNotification);names[i].setJustificationType(juce::Justification::centred);names[i].setColour(juce::Label::textColourId,juce::Colour(0xffc4bddb));names[i].setFont(juce::FontOptions(11));
      auto& slider=controls[i];slider.setRange(0,127,1);slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);slider.setTextBoxStyle(juce::Slider::TextBoxBelow,false,60,20);slider.setColour(juce::Slider::rotarySliderFillColourId,juce::Colour(0xff000000|drc::rainbow(i/8.)));slider.setColour(juce::Slider::rotarySliderOutlineColourId,juce::Colour(0xff343044));slider.setColour(juce::Slider::thumbColourId,juce::Colour(0xfff3edff));slider.setColour(juce::Slider::textBoxOutlineColourId,juce::Colours::transparentBlack);
      slider.onValueChange=[this,i]{values[knobBank*8+i]=int(controls[i].getValue());};
    }
    transportValue.fill(-1);syncKnobs();lights.setEnabled(false);
    if(preview){simulation=true;mode.setSelectedId(2,juce::dontSendNotification);for(int i=0;i<4;++i)values[4+i]=32+i*30;syncKnobs();appendLog("Preview only / no devices opened");appendLog("99 24 64  | Note on 36 / ch 10 / vel 100");appendLog("B0 22 7F  | CC 34 / ch 1 / value 127");appendLog("B0 22 40  | CC 34 / ch 1 / value 64");log.setText(lines.joinIntoString("\n"),false);animate();}else startTimerHz(30);
  }
  ~SpectrumPanel()override{stopTimer();if(pads)pads->cancel();if(audio)audio->cancel();pads.reset();audio.reset();}
  void resized()override{
    listen.setBounds(30,100,205,36);connect.setBounds(245,100,180,36);demo.setBounds(435,100,140,36);lights.setBounds(585,100,220,36);guide.setBounds(820,100,190,36);save.setBounds(getWidth()-185,100,155,36);
    mode.setBounds(30,147,300,32);rgbMode.setBounds(345,147,240,32);bank.setBounds(600,147,240,32);reset.setBounds(855,147,225,32);
    auto area=body();knobsArea=area.removeFromLeft(270);area.removeFromLeft(18);padArea=area.removeFromLeft(std::min(390,area.getWidth()/2));area.removeFromLeft(18);scopeArea=area.removeFromTop(240);area.removeFromTop(18);logArea=area;
    auto knobs=knobsArea.reduced(12);knobs.removeFromTop(55);const int height=knobs.getHeight()/4,width=knobs.getWidth()/2;
    for(int i=0;i<8;++i){auto cell=juce::Rectangle<int>(knobs.getX()+(i%2)*width,knobs.getY()+(i/2)*height,width,height);names[i].setBounds(cell.removeFromTop(22));controls[i].setBounds(cell.reduced(4,3));}
    auto text=logArea.reduced(15);text.removeFromTop(178);log.setBounds(text);
  }
  void paint(juce::Graphics& g)override{
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff211735),0,0,juce::Colour(0xff080d19),float(getWidth()),float(getHeight()),false));g.fillAll();
    g.setColour(juce::Colour(0xfff3edff));g.setFont(juce::FontOptions(30).withStyle("Bold"));g.drawText(juce::String(appName)+" / PRISM",30,22,650,38,juce::Justification::centredLeft);
    g.setFont(juce::FontOptions(14));g.setColour(juce::Colour(0xffbcb1d4));g.drawText("Rainbow spectrum, pad colors and controller diagnostics",32,65,800,24,juce::Justification::centredLeft);
    g.setFont(juce::FontOptions(12));g.setColour(juce::Colour(0xff8fe7c7));g.drawText(simulation?"DEMO SIGNAL":audio?"WINDOWS OUTPUT CAPTURE":"AUDIO CAPTURE OFF",getWidth()-320,32,290,25,juce::Justification::centredRight);
    panel(g,knobsArea,"KNOBS / BANK "+juce::String(knobBank+1)+" / ABS");panel(g,padArea,"PAD MIRROR / BANK "+juce::String(displayBank()+1));panel(g,scopeArea,"FREQUENCY SPECTRUM");panel(g,logArea,showGuide?"CONTROL GUIDE / VERIFIED CAPTURE":"MIDI / CAPTURED PRESET LABELS");
    if(showGuide){
      auto r=logArea.reduced(18);r.removeFromTop(35);g.setFont(juce::FontOptions(15));g.setColour(juce::Colour(0xffe2d8f0));
      g.drawFittedText("FULL LEVEL: fixed velocity (127 in our capture).\n16 LEVEL: one note across all pads, velocities 8-127.\nLeave 16 LEVEL off for distinct section-trigger pads.\n\nSHIFT: first-line pad settings (presets, curves, aftertouch, lights).\nSHIFT + NOTE REPEAT: second-line repeat/swing/tempo settings.\nHOLD means a long press, not a separate button.\n\nCaptured transport: CC19-24 / channel 1.\nLong PREV: CC25 (127 then 0). Long PLAY: CC27 (127).\nThese labels describe our captured preset; custom assignments may differ.",r,juce::Justification::topLeft,16);
    }else{
      auto r=logArea.reduced(15);r.removeFromTop(34);const int w=r.getWidth()/4;const auto now=juce::Time::getMillisecondCounterHiRes();
      for(int i=0;i<8;++i){auto tile=juce::Rectangle<int>(r.getX()+(i%4)*w,r.getY()+(i/4)*49,w-5,44);const bool flash=transportSeen[i]>0&&now-transportSeen[i]<650;
        g.setColour(juce::Colour(flash?0xff564280:0xff242337));g.fillRoundedRectangle(tile.toFloat(),6);g.setColour(juce::Colour(0xffe2d8f0));g.setFont(juce::FontOptions(13).withStyle("Bold"));g.drawText(drc::jp1::transportNames[i],tile.removeFromTop(23),juce::Justification::centred);
        g.setFont(juce::FontOptions(12));g.drawText("CC"+juce::String(drc::jp1::transportCC[i])+" / "+(transportValue[i]<0?"--":juce::String(transportValue[i])),tile,juce::Justification::centred);
      }
      r.removeFromTop(102);auto meter=r.removeFromTop(32);g.setColour(juce::Colour(0xff242337));g.fillRoundedRectangle(meter.toFloat(),5);g.setColour(juce::Colour(0xff275e60));g.fillRoundedRectangle(meter.withWidth(int(meter.getWidth()*lastVelocity/127.f)).toFloat(),5);g.setFont(juce::FontOptions(14));g.setColour(juce::Colours::white);g.drawText(lastNote<0?"Strike a pad to see note and velocity":"Last note "+juce::String(lastNote)+" / ch "+juce::String(lastChannel)+" / velocity "+juce::String(lastVelocity),meter.reduced(8,0),juce::Justification::centredLeft);
    }
    auto graph=scopeArea.toFloat().reduced(18);graph.removeFromTop(38);graph.removeFromBottom(35);
    for(int line=0;line<5;++line){g.setColour(juce::Colour(0xff29293e));g.drawHorizontalLine(int(graph.getBottom()-graph.getHeight()*line/4),graph.getX(),graph.getRight());}
    const float width=graph.getWidth()/64;for(int i=0;i<64;++i){const auto color=juce::Colour(0xff000000|drc::rainbow(double(i)/72+param(2)));auto rect=juce::Rectangle<float>(graph.getX()+i*width,graph.getBottom()-display[i]*graph.getHeight(),std::max(1.f,width-2),std::max(2.f,display[i]*graph.getHeight()));g.setGradientFill(juce::ColourGradient(color.brighter(.4f),rect.getTopLeft(),color.withAlpha(.4f),rect.getBottomLeft(),false));g.fillRoundedRectangle(rect,2);}
    g.setFont(juce::FontOptions(10));g.setColour(juce::Colour(0xffb6abc9));for(const auto& tick:std::array<std::pair<double,const char*>,5>{{{30,"30 Hz"},{180,"180 Hz"},{1000,"1 kHz"},{6000,"6 kHz"},{18000,"18 kHz"}}}){const auto x=graph.getX()+float(std::log(tick.first/30)/std::log(600.))*graph.getWidth();g.drawText(tick.second,std::clamp(x-24,graph.getX(),graph.getRight()-48),graph.getBottom()+12,48,20,juce::Justification::centred);}
    auto grid=padArea.toFloat().reduced(18);grid.removeFromTop(55);grid.removeFromBottom(100);const float side=std::min(grid.getWidth(),grid.getHeight());grid=juce::Rectangle<float>(side,side).withCentre(grid.getCentre());
    const auto frame=currentFrame();for(int row=0;row<4;++row)for(int col=0;col<4;++col){const int pad=(3-row)*4+col,index=displayBank()*16+pad;auto rect=juce::Rectangle<float>(grid.getX()+col*side/4+5,grid.getY()+row*side/4+5,side/4-10,side/4-10);const auto color=juce::Colour(0xff000000|frame[index]);const bool lit=frame[index]!=0;
      for(int glow=4;glow>0;--glow){g.setColour(color.withAlpha(lit?.025f*float(5-glow):0.f));g.fillRoundedRectangle(rect.expanded(float(glow*2)),12);}
      g.setGradientFill(juce::ColourGradient(lit?color.withMultipliedBrightness(1.5f):juce::Colour(0xff292637),rect.getCentre(),lit?color.darker(.3f):juce::Colour(0xff191926),rect.getBottomLeft(),true));g.fillRoundedRectangle(rect,10);g.setColour(held[index]?juce::Colours::white:lit?color.brighter(.4f):juce::Colour(0xff454050));g.drawRoundedRectangle(rect,10,held[index]?3.f:1.f);g.setFont(juce::FontOptions(12));g.setColour(juce::Colours::white.withAlpha(.8f));g.drawText(juce::String(pad+1),rect.reduced(8),juce::Justification::bottomLeft);
    }
    g.setFont(juce::FontOptions(12));g.setColour(juce::Colour(0xffc4b8d8));auto footer=padArea.reduced(20);footer.setTop(padArea.getBottom()-98);
    juce::String detail=mode.getSelectedId()>=4?"All 16 pads / selected bank":mode.getSelectedId()==2?"Knobs 5-8: column height / 0 to 127":mode.getSelectedId()==3?(sweep.running()?"Sweep: bank "+juce::String(sweep.bank()+1)+" / pad "+juce::String(sweep.pad()+1)+" / "+juce::String(sweep.color()==0?"RED":sweep.color()==1?"GREEN":"BLUE"):"Red > green > blue / all pads and banks"):"SUB          BODY          EDGE          AIR";g.drawFittedText(detail,footer.removeFromTop(35),juce::Justification::centred,2);
    g.setFont(juce::FontOptions(15).withStyle("Bold"));g.setColour(output?juce::Colour(0xff8fe7c7):juce::Colour(0xffff9ed1));g.drawFittedText(output?"PAD LIGHTS ON":"PAD LIGHTS OFF / CLICK START",footer.removeFromTop(28),juce::Justification::centred,1);
    g.setFont(juce::FontOptions(13));g.setColour(juce::Colour(0xffd5c7e5));const auto lit=std::count_if(frame.begin()+displayBank()*16,frame.begin()+displayBank()*16+16,[](auto c){return c!=0;});g.drawText("Brightness "+juce::String(int(param(3)*100))+"% / preview lit pads "+juce::String(int(lit))+"/16",footer.removeFromTop(25),juce::Justification::centred);
    g.setColour(juce::Colour(0xffd5c7e5));g.drawFittedText(audioText+" / "+padText,30,getHeight()-120,getWidth()-60,32,juce::Justification::centredLeft,2);
    g.setFont(juce::FontOptions(14));g.setColour(juce::Colour(0xffc5b7d8));g.drawFittedText("FULL LEVEL = fixed velocity. 16 LEVEL = one note at 16 strengths. CONTROL GUIDE explains Shift and long presses.",30,getHeight()-80,getWidth()-60,23,juce::Justification::centredLeft,1);
    g.drawFittedText("Spectrum visualization only (no audio EQ). Captures all sound on the default Windows output. STOP / RESTORE disconnects and restores touched banks.",30,getHeight()-50,getWidth()-60,30,juce::Justification::centredLeft,2);
  }
private:
  juce::TextButton listen,connect,demo,lights,save,guide,reset;juce::ComboBox mode,rgbMode,bank;juce::TextEditor log;
  bool showGuide=false;std::array<int,8> transportValue{};std::array<double,8> transportSeen{};int lastNote=-1,lastChannel=0,lastVelocity=0;
  std::array<juce::Slider,8> controls;std::array<juce::Label,8> names;std::array<int,24> values{};int knobBank=0;
  juce::Rectangle<int> knobsArea,padArea,scopeArea,logArea;std::array<bool,48> held{};
  std::unique_ptr<drc::JamJumProcess> pads,audio;std::unique_ptr<juce::FileChooser> chooser;
  std::array<uint32_t,128> previousCC{};std::array<float,64> display{};std::array<float,4> bands{};
  drc::jp1::ColorSweep sweep;bool simulation=false,output=false;double clock=0,lastOutputReport=0;uint32_t lastDropped=0,lastReportedPackets=0;
  juce::String audioText="Capture off",padText="Controller disconnected";juce::StringArray lines,history;uint64_t trimmed=0;
  juce::Rectangle<int> body()const{return {30,195,getWidth()-60,getHeight()-335};}
  float param(int i)const{return drc::jp1::absoluteKnob(values[knobBank*8+i]);}
  int displayBank()const{return pads&&pads->hasPreset()?pads->bank():bank.getSelectedId()>1?bank.getSelectedId()-2:0;}
  void syncKnobs(){for(int i=0;i<8;++i)controls[i].setValue(values[knobBank*8+i],juce::dontSendNotification);}
  void stopPads(){output=false;sweep.stop();if(pads){pads->clearFrame();pads->requestBank(-1);pads->cancel();}lights.setButtonText("START PAD LIGHTS");}
  void appendLog(const juce::String& text){lines.add(text);history.add(text);if(lines.size()>120)lines.remove(0);if(history.size()>4096){history.remove(0);++trimmed;}}
  void saveLog(){
    chooser=std::make_unique<juce::FileChooser>("Save JP-1 MIDI log",juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("JP1-midi-log.txt"),"*.txt");
    const auto snapshot="JP-1 diagnostics / earlier trimmed lines: "+juce::String(trimmed)+"\n"+audioText+" / "+padText+"\n"+rgbMode.getText()+" / "+mode.getText()+" / lights "+(output?"ON":"OFF")+" / brightness "+juce::String(param(3))+"\n"+history.joinIntoString("\n");
    chooser->launchAsync(juce::FileBrowserComponent::saveMode|juce::FileBrowserComponent::canSelectFiles|juce::FileBrowserComponent::warnAboutOverwriting,[safe=juce::Component::SafePointer<SpectrumPanel>(this),snapshot](const juce::FileChooser& result){if(!safe)return;const auto file=result.getResult();if(file==juce::File())return;safe->appendLog(file.replaceWithText(snapshot)?"Saved MIDI log: "+file.getFullPathName():"Could not save MIDI log.");});
  }
  static void panel(juce::Graphics& g,juce::Rectangle<int> rect,const juce::String& title){auto r=rect.toFloat();g.setColour(juce::Colour(0xff111321));g.fillRoundedRectangle(r,16);g.setColour(juce::Colour(0xff342941));g.drawRoundedRectangle(r,16,1);g.setColour(juce::Colour(0xffd6cce9));g.setFont(juce::FontOptions(13).withStyle("Bold"));g.drawText(title,rect.reduced(18).removeFromTop(25),juce::Justification::centredLeft);}
  drc::jp1::Frame currentFrame()const{
    if(mode.getSelectedId()>=4){constexpr drc::jp1::RGB colors[]{0xff0000,0x00ff00,0x0000ff,0xffffff};drc::jp1::Frame frame;frame.fill(drc::jp1::dim(colors[mode.getSelectedId()-4],param(3)));return frame;}
    if(mode.getSelectedId()==3)return sweep.frame(param(3));
    std::array<float,4> levels=bands;if(mode.getSelectedId()==2)for(int i=0;i<4;++i)levels[i]=param(i+4);
    return drc::spectrumPads(levels,param(2),param(3));
  }
  void animate(){
    clock+=1./30;std::array<float,64> measured{};if(audio)measured=audio->spectrum();bands.fill(0);
    for(int i=0;i<64;++i){float target=0;if(simulation)target=float(.12+.7*std::pow(.5+.5*std::sin(i*.19+clock*1.6),2)*(.6+.4*std::sin(i*.53-clock)));else if(measured[i]>0)target=float(std::clamp<double>((20*std::log10(measured[i])+(-24+param(0)*54)+60)/60,0.,1.));display[i]=std::max(target,display[i]-float((.2+param(1)*2.8)/30));bands[i/16]=std::max(bands[i/16],display[i]);}
    if(output&&pads&&pads->hasPreset()){
      if(mode.getSelectedId()==3){sweep.tick(pads->bank(),juce::Time::getMillisecondCounterHiRes());if(!sweep.running()){appendLog("Three-bank RGB sweep finished. Restoring controller.");stopPads();return;}pads->requestBank(sweep.bank());}else pads->requestBank(bank.getSelectedId()-2);
      pads->submit(currentFrame());
    }
  }
  void midi(const drc::jp1::MidiEvent& event){
    const auto& b=event.bytes;juce::String hex;for(size_t i=0;i<std::min<size_t>(event.size,b.size());++i)hex+=juce::String::toHexString(b[i]).paddedLeft('0',2).toUpperCase()+" ";
    juce::String kind;const int type=b[0]&0xf0,ch=(b[0]&15)+1;
    if(event.size>=3&&(type==0x90||type==0x80)){const bool on=type==0x90&&b[2]!=0;if(on){lastNote=b[1];lastChannel=ch;lastVelocity=b[2];}kind=juce::String(on?"Note on ":"Note off ")+juce::String(b[1])+" / ch "+juce::String(ch)+" / vel "+juce::String(b[2]);if(pads){const auto map=pads->padMap();for(int i=0;i<48;++i)if(map[i*4]+1==ch&&map[i*4+1]==b[1])held[i]=on;}}
    else if(event.size>=3&&type==0xb0){
      kind="CC "+juce::String(b[1])+" / ch "+juce::String(ch)+" / value "+juce::String(b[2]);
      const int button=drc::jp1::capturedTransport(ch,b[1]);if(button>=0){transportValue[button]=b[2];transportSeen[button]=juce::Time::getMillisecondCounterHiRes();kind+=" / captured: "+juce::String(drc::jp1::transportNames[button]);}
    }
    else if(b[0]==0xfa)kind="MIDI Start";else if(b[0]==0xfb)kind="MIDI Continue";else if(b[0]==0xfc)kind="MIDI Stop";else if(b[0]==0xf8)kind="MIDI Clock";else if(b[0]==0xf0)kind="SysEx";else kind="MIDI status "+juce::String::toHexString(b[0]);
    appendLog(juce::String(event.time)+"  "+hex+" | "+kind+(event.size>b.size()?" [truncated; "+juce::String(event.size)+" bytes]":""));
  }
  void timerCallback()override{
    if(audio){const auto phase=audio->phase();audioText=phase==drc::jp1::ready?"Listening to Windows output":phase==drc::jp1::starting?"Opening capture":"Capture stopped / unavailable";listen.setButtonText("STOP LISTENING");if(audio->finished&&!audio->isThreadRunning()){audio.reset();listen.setButtonText("LISTEN TO WINDOWS OUTPUT");}}
    if(pads){
      padText=juce::String(drc::jp1::phaseText(pads->phase()))+(pads->hasPreset()?" / pad bank "+juce::String(pads->bank()+1):"")+" / driver RGB packets "+juce::String(pads->colorPackets())+" / frames "+juce::String(pads->colorFrames());
      if(pads->outputErrorCode())padText+=" / OUTPUT ERROR "+juce::String(pads->outputErrorCode());connect.setButtonText("DISCONNECT / RESTORE");
      if(pads->hasPreset()){
        const auto map=pads->knobMap();const auto events=pads->controls();knobBank=pads->knobBank();
        for(int cc=0;cc<128;++cc)if(events[cc]!=previousCC[cc]){previousCC[cc]=events[cc];const int value=events[cc]&127,channel=(events[cc]>>8)&255,index=drc::jp1::knobIndex(map,channel,cc,knobBank);if(index<0)continue;
          values[index]=value;
        }
      }
      for(const auto& event:pads->takeEvents())midi(event);
      syncKnobs();
      const auto now=juce::Time::getMillisecondCounterHiRes();if(pads->colorPackets()!=lastReportedPackets&&now-lastOutputReport>1000){lastReportedPackets=pads->colorPackets();lastOutputReport=now;appendLog(padText+" / requested lit pads "+juce::String(pads->litPads())+" (driver completion, not LED confirmation)");}
      if(pads->droppedEvents()!=lastDropped){lastDropped=pads->droppedEvents();appendLog("Capture queue overflow / dropped events: "+juce::String(lastDropped));}
      if(pads->finished&&!pads->isThreadRunning()){appendLog(padText);output=false;sweep.stop();held={};pads.reset();previousCC={};connect.setButtonText("CONNECT INPUT");lights.setButtonText("START PAD LIGHTS");}
    }
    lights.setEnabled(pads&&pads->hasPreset());lights.setButtonText(output?"STOP / RESTORE":"START PAD LIGHTS");lights.setColour(juce::TextButton::buttonColourId,juce::Colour(output?0xff286450:0xff7c285c));bank.setEnabled(mode.getSelectedId()!=3);
    animate();const auto text=lines.joinIntoString("\n");if(text!=log.getText()){log.setText(text,false);log.moveCaretToEnd();}repaint();
  }
};
class Window final:public juce::DocumentWindow {
public:Window():DocumentWindow(appName,juce::Colour(0xff090b16),allButtons){setUsingNativeTitleBar(true);setContentOwned(new SpectrumPanel,true);setResizable(true,false);setResizeLimits(1220,850,2560,1600);centreWithSize(1440,940);setVisible(true);}
  void closeButtonPressed()override{juce::JUCEApplication::getInstance()->systemRequestedQuit();}
};
class App final:public juce::JUCEApplication {
public:
  const juce::String getApplicationName()override{return appName;}const juce::String getApplicationVersion()override{return "0.1.0a1";}
  void initialise(const juce::String& commandLine)override{
    auto args=juce::StringArray::fromTokens(commandLine,true);if(args.size()==2&&args[0]=="--render-preview"){
      SpectrumPanel panel(true);panel.setVisible(true);juce::Image image(juce::Image::ARGB,1440,940,true,juce::SoftwareImageType());{juce::Graphics g(image);panel.paintEntireComponent(g,true);}auto stream=juce::File(args[1].unquoted()).createOutputStream();if(!stream||!stream->setPosition(0)||stream->truncate().failed()||!juce::PNGImageFormat().writeImageToStream(image,*stream))setApplicationReturnValue(1);quit();return;
    }window=std::make_unique<Window>();
  }
  void shutdown()override{window.reset();}
private:std::unique_ptr<Window> window;
};
}
START_JUCE_APPLICATION(App)


