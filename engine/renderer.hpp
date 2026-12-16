#pragma once
// Vic Engine Lite — renderer: software 3D (R6 blocky), captions, scene frame.
#include "core.hpp"
#include "logic.hpp"
#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace viclite {
struct Canvas {
  std::vector<unsigned char> buf = std::vector<unsigned char>(W*H*3);
  void set(int x,int y,RGB c){ if(x<0||y<0||x>=W||y>=H) return; size_t i=((size_t)y*W+x)*3; buf[i]=c.r;buf[i+1]=c.g;buf[i+2]=c.b; }
  void rect(int x,int y,int w,int h,RGB c){ for(int j=std::max(0,y);j<std::min(H,y+h);j++) for(int i=std::max(0,x);i<std::min(W,x+w);i++) set(i,j,c); }
  void circle(int cx,int cy,int r,RGB c){ for(int y=cy-r;y<cy+r;y++) for(int x=cx-r;x<cx+r;x++) if((x-cx)*(x-cx)+(y-cy)*(y-cy)<r*r) set(x,y,c); }
  void poly(std::vector<std::pair<double,double>> pts, RGB c){
    double mn=1e9,mx=-1e9; for(auto&p:pts){mn=std::min(mn,p.second);mx=std::max(mx,p.second);}
    for(int y=std::max(0,(int)std::floor(mn));y<=std::min(H-1,(int)std::ceil(mx));y++){
      std::vector<double> xs;
      for(size_t i=0;i<pts.size();i++){ auto [x1,y1]=pts[i]; auto [x2,y2]=pts[(i+1)%pts.size()];
        if((y1<=y&&y2>y)||(y2<=y&&y1>y)) xs.push_back(x1+(y-y1)/(y2-y1)*(x2-x1)); }
      std::sort(xs.begin(),xs.end());
      for(size_t k=0;k+1<xs.size();k+=2) for(int x=std::max(0,(int)std::ceil(xs[k]));x<=std::min(W-1,(int)xs[k+1]);x++) set(x,y,c);
    } }
  void gradient(RGB a, RGB b){ for(int y=0;y<H;y++){ double t=(double)y/H;
    rect(0,y,W,1,{(int)(a.r+(b.r-a.r)*t),(int)(a.g+(b.g-a.g)*t),(int)(a.b+(b.b-a.b)*t)}); } }
};
struct Proj { double x, y, s; };
Proj project(double x, double y, double z, double t);
void box(Canvas& cv, double x, double y, double z, double w, double h, double d, RGB col, double t);
void drawText(Canvas& cv, std::string str, int cx, int y, int scale, RGB col);
void character(Canvas& cv, const Value& ch, double x, double z, double t, bool speaking, double phase,
               const ActorState& st = ActorState{});
void prop(Canvas& cv, const Value& p, double t);
Canvas frame(const Value& script, double t);
}  // namespace viclite
