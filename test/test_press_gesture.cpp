#include "glove/Input.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>
using namespace glove;
struct Run {
  PressOnset detector;
  uint32_t now = 0;
  unsigned requests = 0;
  std::vector<PressEvent> events;
  PressResult feed(uint32_t ir, bool contact = true) {
    auto r = detector.sample(now, ir, contact); now += 40;
    requests += r.sos; events.push_back(r.event); return r;
  }
  void rest(unsigned n = 90) { while(n--) feed(60000); }
  void held(unsigned n = 100, int direction = 1) { while(n--) feed(60000+direction*2000); }
  bool saw(PressEvent e) const { for(auto v:events) if(v==e) return true; return false; }
};
int main() {
  for(int direction:{-1,1}) {
    Run r;r.rest();assert(r.saw(PressEvent::Ready));
    auto first=r.feed(60000+direction*2000);assert(!first.sos);
    auto second=r.feed(60000+direction*2000);
    assert(second.event==PressEvent::Candidate && second.confirmedSamples==1);
    auto fired=r.feed(60000+direction*2000);
    assert(fired.sos && fired.onsetElapsedMs==40 && fired.confirmedSamples==2);
    assert(r.requests==1); // 80 ms from first changed sample, not two seconds.
    r.held(200,direction);assert(r.requests==1);
    r.detector.reset();r.held(200,direction);assert(r.requests==1);
    r.feed(0,false);r.held(200,direction);assert(r.requests==1);
    r.rest(30);assert(r.saw(PressEvent::Released));
    r.rest();r.held(3,direction);assert(r.requests==2);
  }
  Run spike;spike.rest();spike.feed(64000);spike.rest();assert(spike.requests==0);
  Run doubleGlitch;doubleGlitch.rest();doubleGlitch.feed(64000);doubleGlitch.feed(64000);
  doubleGlitch.rest();assert(doubleGlitch.requests==0); // Do not fire on delayed median after release.
  Run gap;gap.rest();gap.held(2);gap.now+=500;gap.held();assert(gap.requests==0);
  Run loss;loss.rest();loss.held(2);loss.feed(0,false);loss.held(40);assert(loss.requests==0);
  Run saturated;saturated.rest();saturated.held(2);saturated.feed(260000);saturated.held(40);
  assert(saturated.requests==0);
  Run reset;reset.rest();reset.held(2);reset.detector.reset();reset.held(40);assert(reset.requests==0);
  Run broad;bool movement=false;
  for(unsigned i=0;i<250;++i){
    auto r=broad.feed(uint32_t(200000+20000*std::sin(6.28318530718*i/16)));
    movement|=std::string(r.baselineState)=="movement";assert(r.event!=PressEvent::Ready && !r.sos);
  }
  assert(movement);broad.rest(100);assert(broad.saw(PressEvent::Ready));
  broad.held(3);assert(broad.requests==1);
  Run drift;
  for(unsigned i=0;i<100;++i)drift.feed(60000+i*80);
  assert(!drift.saw(PressEvent::Ready));drift.rest(100);assert(drift.saw(PressEvent::Ready));
  Run confirmation;confirmation.rest(60);assert(!confirmation.saw(PressEvent::Ready));
  confirmation.now+=500;confirmation.rest(60);assert(!confirmation.saw(PressEvent::Ready));
  confirmation.rest(20);assert(confirmation.saw(PressEvent::Ready));
  for(float bpm:{30.f,40.f,65.f,120.f,180.f,210.f,220.f})
    for(float phase:{0.f,.8f,1.6f,2.4f,3.2f,4.f,4.8f,5.6f}){
      Run pulse;
      for(unsigned i=0;i<1000;++i){
        float wave=1600*std::sin(6.28318530718f*bpm/60*i/25+phase);
        auto r=pulse.feed(uint32_t(100000+wave+i*60));assert(!r.sos && !r.artifact);
      }
    }
  for(float bpm:{40.f,65.f,120.f}){
    Run pulse;
    for(unsigned i=0;i<125;++i)pulse.feed(uint32_t(100000+1600*std::sin(6.28318530718f*bpm/60*i/25)));
    assert(pulse.saw(PressEvent::Ready));
    for(unsigned i=125;i<135;++i)pulse.feed(uint32_t(112000+1600*std::sin(6.28318530718f*bpm/60*i/25)));
    assert(pulse.requests==1);
  }
  Run wrap;wrap.now=UINT32_MAX-3700;wrap.rest();wrap.held(3);assert(wrap.requests==1);
  std::cout<<"Immediate optical onset checks passed bounded latency, polarity, single/double-glitch rejection, current-sample confirmation, one-shot/rearm, reset/contact/gaps, startup quality, pulse waves and rollover.\n";
}
