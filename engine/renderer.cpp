#include "renderer.hpp"
#include "animation.hpp"
#include "avatar_render.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>

namespace viclite {
// 5x7 font
static const std::map<char,std::vector<std::string>> FONT = {
{'A',{"01110","10001","10001","11111","10001","10001","10001"}},{'B',{"11110","10001","10001","11110","10001","10001","11110"}},
{'C',{"01110","10001","10000","10000","10000","10001","01110"}},{'D',{"11100","10010","10001","10001","10001","10010","11100"}},
{'E',{"11111","10000","10000","11110","10000","10000","11111"}},{'F',{"11111","10000","10000","11110","10000","10000","10000"}},
{'G',{"01110","10001","10000","10111","10001","10001","01111"}},{'H',{"10001","10001","10001","11111","10001","10001","10001"}},
{'I',{"01110","00100","00100","00100","00100","00100","01110"}},{'J',{"00111","00010","00010","00010","00010","10010","01100"}},
{'K',{"10001","10010","10100","11000","10100","10010","10001"}},{'L',{"10000","10000","10000","10000","10000","10000","11111"}},
{'M',{"10001","11011","10101","10101","10001","10001","10001"}},{'N',{"10001","11001","10101","10011","10001","10001","10001"}},
{'O',{"01110","10001","10001","10001","10001","10001","01110"}},{'P',{"11110","10001","10001","11110","10000","10000","10000"}},
{'Q',{"01110","10001","10001","10001","10101","10010","01101"}},{'R',{"11110","10001","10001","11110","10100","10010","10001"}},
{'S',{"01111","10000","10000","01110","00001","00001","11110"}},{'T',{"11111","00100","00100","00100","00100","00100","00100"}},
{'U',{"10001","10001","10001","10001","10001","10001","01110"}},{'V',{"10001","10001","10001","10001","10001","01010","00100"}},
{'W',{"10001","10001","10001","10101","10101","11011","10001"}},{'X',{"10001","01010","00100","00100","00100","01010","10001"}},
{'Y',{"10001","01010","00100","00100","00100","00100","00100"}},{'Z',{"11111","00001","00010","00100","01000","10000","11111"}},
{'0',{"01110","10001","10011","10101","11001","10001","01110"}},{'1',{"00100","01100","00100","00100","00100","00100","01110"}},
{'2',{"01110","10001","00001","00110","01000","10000","11111"}},{'3',{"11111","00010","00100","00010","00001","10001","01110"}},
{'4',{"00010","00110","01010","10010","11111","00010","00010"}},{'5',{"11111","10000","11110","00001","00001","10001","01110"}},
{'6',{"00110","01000","10000","11110","10001","10001","01110"}},{'7',{"11111","00001","00010","00100","01000","01000","01000"}},
{'8',{"01110","10001","10001","01110","10001","10001","01110"}},{'9',{"01110","10001","10001","01111","00001","00010","01100"}},
{'!',{"00100","00100","00100","00100","00100","00000","00100"}},{'?',{"01110","10001","00001","00110","00100","00000","00100"}},
{'.',{"00000","00000","00000","00000","00000","00000","00100"}},{',',{"00000","00000","00000","00000","00100","00100","01000"}},
{'\'',{"00100","00100","01000","00000","00000","00000","00000"}},{'-',{"00000","00000","00000","01110","00000","00000","00000"}},
{':',{"00000","00100","00000","00000","00000","00100","00000"}},{' ',{"00000","00000","00000","00000","00000","00000","00000"}}};
void drawText(Canvas& cv, std::string str, int cx, int y, int scale, RGB col){
  for(auto&ch:str) ch=std::toupper((unsigned char)ch);
  int w=(int)str.size()*6*scale-scale, x=cx-w/2;
  auto draw=[&](int ox,int oy,RGB c){ int px=x+ox;
    for(char ch:str){ auto it=FONT.find(ch); const auto& g=it==FONT.end()?FONT.at(' '):it->second;
      for(int j=0;j<7;j++) for(int i=0;i<5;i++) if(g[j][i]=='1') cv.rect(px+i*scale,oy+j*scale,scale,scale,c);
      px+=6*scale; } };
  for(auto [ox,oy]:std::vector<std::pair<int,int>>{{-2,0},{2,0},{0,-2},{0,2}}) draw(ox,y+oy,{0,0,0});
  draw(0,y,col);
}
Proj project(double x,double y,double z,double t){
  double a=cameraAngle(t), ca=std::cos(a), sa=std::sin(a);
  double rx=x*ca-(z-1)*sa, rz=x*sa+(z-1)*ca+1, s=84/(1+rz*0.16);
  return {W/2+rx*s, H*0.72-(y+rz*0.55)*s*0.92, s};
}
void box(Canvas& cv,double x,double y,double z,double w,double h,double d,RGB col,double t){
  auto c=[&](double dx,double dy,double dz){ auto p=project(x+dx,y+dy,z+dz,t); return std::make_pair(p.x,p.y); };
  cv.poly({c(-w/2,h,-d/2),c(w/2,h,-d/2),c(w/2,h,d/2),c(-w/2,h,d/2)},shade(col,1.15));
  cv.poly({c(-w/2,0,-d/2),c(w/2,0,-d/2),c(w/2,h,-d/2),c(-w/2,h,-d/2)},col);
  cv.poly({c(w/2,0,-d/2),c(w/2,0,d/2),c(w/2,h,d/2),c(w/2,h,-d/2)},shade(col,0.72));
}
void character(Canvas& cv,const Value& ch,double x,double z,double t,bool speaking,double phase,
               const ActorState& st){
  Pose pose=characterPose(t,speaking,phase);
  double bob=pose.bob*(1-st.sit), swing=pose.swing;
  RGB skin=hexcol(ch.at("skin").s("#f5cd30")), torso=hexcol(ch.at("torso").s("#888888")),
      legs=hexcol(ch.at("legs").s("#444444")), hair=hexcol(ch.at("hair").s("#333333")),
      arms=hexcol(ch.at("arms").s(ch.at("torso").s("#888888")));
  double cx=x+st.dx+(st.shake?std::sin(t*55+phase)*0.05*st.shake:0);
  double cz=z+st.dz, baseY=st.y+bob, sc=st.scale*ch.at("height").n(1.0);
  double cosR=std::cos(st.rotY), sinR=std::sin(st.rotY);
  // Draw one body part in actor-local space, applying sit/spin/fall/scale.
  // dx: sideways, y: bottom height, dz: depth, w/h/d: size.
  auto part=[&](double dx,double y,double dz,double w,double h,double d,RGB col){
    dx*=sc; y*=sc; dz*=sc; w*=sc; h*=sc; d*=sc;
    double rx=dx*cosR, rz=dz+dx*sinR*0.6;
    double rw=std::max(0.07,w*std::abs(cosR));
    double cy=y+h/2;  // fall: rotate part centre around the feet
    double fx=rx*std::cos(st.tilt)+cy*std::sin(st.tilt);
    double fy=-rx*std::sin(st.tilt)+cy*std::cos(st.tilt);
    box(cv,cx+fx,baseY+fy-h/2,cz+rz,rw,h,d,col,t);
  };
  double sitDrop=0.55*st.sit;
  double legSwing=st.walk?std::sin(t*9+phase)*0.22*st.walk:0;
  // Real R6 (1 unit = 2 studs): legs 1x2x1 flush, torso 2x2x1,
  // arms 1x2x1 flush, head 1.2 barrel approximated by bevel stack.
  if(st.sit>0.5){  // legs stretched forward
    part(-0.25,0.02,-0.5,0.5,0.5,1.0,legs);
    part( 0.25,0.02,-0.5,0.5,0.5,1.0,legs);
  } else {
    part(-0.25,legSwing>0?legSwing*0.4:0,legSwing,0.5,1.0,0.5,legs);
    part( 0.25,legSwing<0?-legSwing*0.4:0,-legSwing,0.5,1.0,0.5,legs);
  }
  part(0,1.0-sitDrop,0,1.0,1.0,0.5,torso);
  double armSwing=swing*(0.4+st.walk);
  part(-0.75,1.0-sitDrop+armSwing*0.15+st.armUp*0.8,0,0.5,1.0,0.5,arms);
  if(st.wave>0.05)  // right arm up, waving
    part(0.75+std::sin(t*11+phase)*0.16*st.wave,2.0-sitDrop,0,0.5,1.0,0.5,arms);
  else if(st.wave<-0.05)  // point forward
    part(0.75,1.5-sitDrop,-0.5,0.5,0.5,1.0,arms);
  else
    part(0.75,1.0-sitDrop-armSwing*0.15+st.armUp*0.8,0,0.5,1.0,0.5,arms);
  // barrel head: bevel slices (narrow bottom/top, wide middle)
  part(0,2.0-sitDrop,0,0.5,0.1,0.5,skin);
  part(0,2.08-sitDrop,0,0.6,0.44,0.6,skin);
  part(0,2.5-sitDrop,0,0.5,0.1,0.5,skin);
  if(ch.at("hair_style").s()=="bald") part(0,2.44-sitDrop,0.14,0.56,0.08,0.3,hair);
  else if(ch.at("hair_style").s()=="buzz") part(0,2.5-sitDrop,0,0.64,0.12,0.64,hair);
  else part(0,2.38-sitDrop,0,0.62,0.18,0.62,hair);
  dressAvatar([&](double dx,double y,double dz,double w,double h,double d,RGB c){ part(dx,y,dz,w,h,d,c); },ch,sitDrop);
  if(ch.at("creature").s()=="dragon"){
    part(-0.95,1.7-sitDrop,0.25,0.9,0.55,0.08,hexcol("#ffba08"));
    part( 0.95,1.7-sitDrop,0.25,0.9,0.55,0.08,hexcol("#ffba08"));
    part(-0.25,2.5-sitDrop,0,0.12,0.3,0.12,{255,255,255});
    part( 0.25,2.5-sitDrop,0,0.12,0.3,0.12,{255,255,255});
  }
  if(cosR>0.25&&std::abs(st.tilt)<0.6){  // face only when facing camera-ish
    double headCy=(2.3-sitDrop)*sc;
    double fx=headCy*std::sin(st.tilt), fy=headCy*std::cos(st.tilt);
    auto hp=project(cx+fx,baseY+fy,cz-0.32*sc,t);
    (void)pose;
    for(int e=-1;e<=1;e+=2)  // classic oval eyes
      for(int dy=-9;dy<=9;dy++) for(int dx=-4;dx<=4;dx++)
        if(dx*dx/16.0+dy*dy/81.0<=1.0)
          cv.set((int)(hp.x+e*hp.s*0.13*cosR)+dx,(int)(hp.y-hp.s*0.05)+dy,{20,20,20});
    if(speaking&&pose.mouth>1){ for(int dy=-6;dy<=6;dy++)for(int dx=-7;dx<=7;dx++)
        if(dx*dx/49.0+dy*dy/36.0<=1.0) cv.set((int)hp.x+dx,(int)(hp.y+hp.s*0.13)+dy,{20,20,20}); }
    else for(double a=0.3;a<2.84;a+=0.05){  // smile arc
      int mx=(int)(hp.x+std::cos(a)*hp.s*0.14*cosR), my=(int)(hp.y+hp.s*0.05+std::sin(a)*hp.s*0.1);
      cv.rect(mx-2,my-2,4,4,{20,20,20}); }
  }
}
void prop(Canvas& cv,const Value& p,double t){
  std::string kind=p.at("kind").s("box"); double x=p.at("x").n(), z=p.at("z").n();
  if(kind=="house"){ box(cv,x,0,z,1.9,1.6,1.4,hexcol(p.at("color").s("#f4a261")),t);
    box(cv,x,1.6,z,2.15,0.5,1.6,hexcol(p.at("roof").s("#c1121f")),t);
    box(cv,x,0,z-0.72,0.5,0.9,0.06,hexcol("#5a3a1a"),t); }
  else if(kind=="tree"){ box(cv,x,0,z,0.3,1.1,0.3,hexcol("#7f4f24"),t);
    box(cv,x,1.1,z,1.15,1.15,1.15,hexcol("#2d6a4f"),t); }
  else if(kind=="fountain"){ box(cv,x,0,z,1.7,0.45,1.7,hexcol("#adb5bd"),t);
    box(cv,x,0.45,z,0.35,0.8,0.35,hexcol("#ced4da"),t);
    auto fp=project(x,1.5,z,t); cv.circle((int)fp.x,(int)fp.y,16,{100,200,255}); }
  else box(cv,x,p.at("y").n(),z,p.at("w").n(0.7),p.at("h").n(0.7),p.at("d").n(0.7),hexcol(p.at("color").s("#ffd166")),t);
}
Canvas frame(const Value& script,double t){
  Canvas cv; Value set=loadSet(scriptSetName(script));
  auto sky=set.at("sky").arr;
  cv.gradient(hexcol(sky.size()>0?sky[0].s("#7ec8ff"):"#7ec8ff"),hexcol(sky.size()>1?sky[1].s("#dff4ff"):"#dff4ff"));
  cv.circle(465,110,42,{255,240,170});
  auto pp=[&](double x,double y,double z){ auto p=project(x,y,z,t); return std::make_pair(p.x,p.y); };
  cv.poly({pp(-7,0,-1.5),pp(7,0,-1.5),pp(7,0,6),pp(-7,0,6)},hexcol(set.at("ground").s("#58b368")));
  for(int gx=-5;gx<=5;gx++) for(int gz=0;gz<=4;gz++){ auto p=project(gx,0.02,gz,t);
    cv.circle((int)p.x,(int)p.y,std::max(2,(int)(p.s*0.05)),shade(hexcol(set.at("ground").s("#58b368")),0.85)); }
  std::vector<Value> props=set.at("props").arr;
  std::sort(props.begin(),props.end(),[](const Value&a,const Value&b){return a.at("z").n()>b.at("z").n();});
  for(auto&p:props) prop(cv,p,t);
  auto lines=script.at("lines").arr;
  Value cur=lines[currentLine(script,t)];
  auto states=statesAt(script,t);
  std::vector<std::string> names; for(auto&c:script.at("cast").arr) names.push_back(c.s());
  auto cast=loadCast(names); int n=names.size();
  for(int i=0;i<n;i++){ double spacing=n<=3?2.05:(n==4?1.55:5.4/(n-1)); double x=n==1?0:(i-(n-1)/2.0)*spacing;
    bool speaking=names[i]==cur.at("speaker").s();
    ActorState st=states[names[i]];
    character(cv,cast[names[i]],x,0.4,t,speaking,i*1.7,st);
    auto np=project(x+st.dx,3.05*cast[names[i]].at("height").n(1.0)+st.y,0.4+st.dz,t);
    drawText(cv,cast[names[i]].at("display").s(names[i]),(int)np.x,(int)np.y,2,speaking?RGB{255,230,80}:RGB{255,255,255}); }
  auto title=wrap(script.at("title").s(),26);
  for(size_t i=0;i<std::min<size_t>(title.size(),2);i++) drawText(cv,title[i],W/2,36+(int)i*34,3,{255,255,255});
  cv.rect(18,H-190,W-36,150,{0,0,0});
  auto cap=wrap(cur.at("text").s(),24);
  for(size_t i=0;i<cap.size();i++) drawText(cv,cap[i],W/2,H-168+(int)i*36,3,{255,255,120});
  return cv;
}
}  // namespace viclite
