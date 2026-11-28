// SPDX-License-Identifier: GPL-2.0-or-later
// Build with -I pointing to the pinned Guitarix donor's dsp directory.
#include <cmath>
#include <cstdint>
#include <algorithm>
using std::min;
using std::max;
#define FAUSTFLOAT float
#define __rt_data
#define __rt_func
#define always_inline inline
#define N_(s) s
template<int N> double faustpower(double x) { return std::pow(x,N); }
enum PortIndex { DRIVE,TONE,VOLUME };
#include "gx_pluginlv2.h"
#include "bajatubedriver.cc"
extern "C" void reference(float drive,float tone,float volume,float *x,int n)
{
    auto p=bajatubedriver::plugin();
    p->set_samplerate(44100,p);
    p->connect_ports(DRIVE,&drive,p);
    p->connect_ports(TONE,&tone,p);
    p->connect_ports(VOLUME,&volume,p);
    float silence[4096]={};
    p->mono_audio(4096,silence,silence,p);
    p->mono_audio(n,x,x,p);
    p->delete_instance(p);
}
