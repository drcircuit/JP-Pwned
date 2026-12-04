// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (c) 2026 JP-Pwned contributors
#pragma once
#include "JamJumProtocol.h"
#include <complex>
#include <cmath>
#include <numbers>

namespace drc {
// Streaming, fixed-memory analysis; no audio output or EQ processing.
class SpectrumAnalyzer {
public:
  static constexpr int size=2048,bins=64;
  std::array<float,bins> levels{};
  void push(float sample,double rate){
    ring[position]=std::isfinite(sample)?std::clamp(sample,-8.f,8.f):0;position=(position+1)%size;
    if(++count>=size&&++hop>=1024){hop=0;analyze(rate);}
  }
  void analyze(double rate){
    if(!std::isfinite(rate)||rate<8000||rate>384000)return;
    std::array<std::complex<float>,size> data{};
    for(int i=0;i<size;++i)data[i]=ring[(position+i)%size]*float(.5-.5*std::cos(2*std::numbers::pi*i/(size-1)));
    for(int i=1,j=0;i<size;++i){int bit=size>>1;for(;j&bit;bit>>=1)j^=bit;j^=bit;if(i<j)std::swap(data[i],data[j]);}
    for(int length=2;length<=size;length*=2){const auto angle=-2*std::numbers::pi/length;const std::complex<float> step(float(std::cos(angle)),float(std::sin(angle)));
      for(int i=0;i<size;i+=length){std::complex<float> w(1,0);for(int j=0;j<length/2;++j){const auto a=data[i+j],b=data[i+j+length/2]*w;data[i+j]=a+b;data[i+j+length/2]=a-b;w*=step;}}}
    for(int b=0;b<bins;++b){const double low=30*std::pow(600.,double(b)/bins),high=30*std::pow(600.,double(b+1)/bins);
      const int first=std::clamp(int(std::ceil(low*size/rate)),1,size/2-1),last=std::clamp(int(std::ceil(high*size/rate)),first+1,size/2);
      float peak=0;for(int k=first;k<last;++k)peak=std::max(peak,std::abs(data[k])*4/size);levels[b]=peak;}
  }
private:
  std::array<float,size> ring{};int position=0,hop=0;uint64_t count=0;
};
inline jp1::RGB rainbow(double hue){
  hue-=std::floor(hue);const auto h=hue*6;const int sector=int(h);const auto x=uint32_t(255*(1-std::abs(std::fmod(h,2.)-1)));
  switch(sector){case 0:return 0xff0000|(x<<8);case 1:return (x<<16)|0xff00;case 2:return 0xff00|x;case 3:return (x<<8)|0xff;case 4:return (x<<16)|0xff;default:return 0xff0000|x;}
}
inline jp1::Frame spectrumPads(const std::array<float,4>& levels,double hue,double brightness){
  jp1::Frame frame{};for(int bank=0;bank<3;++bank)for(int col=0;col<4;++col)for(int row=0;row<4;++row){
    const auto color=rainbow(hue+(col+row*.7)/6.1);const auto height=std::clamp(double(levels[col]),0.,1.)*4;
    frame[bank*16+row*4+col]=jp1::dim(color,std::clamp(height-row,0.,1.)*brightness);
  }return frame;
}
}

