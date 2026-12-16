#include "logic.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace viclite {
static std::string low(std::string s){ for(auto&c:s)c=std::tolower((unsigned char)c); return s; }
static double clamp01(double v){ return std::max(0.0,std::min(1.0,v)); }
static double smooth(double v){ v=clamp01(v); return v*v*(3-2*v); }

std::string normalizeAction(const std::string& a){
  std::string s=low(a);
  if(s=="hop"||s=="bounce") return "jump";
  if(s=="falldown"||s=="fall-down"||s=="lie"||s=="trip") return "fall";
  if(s=="turn"||s=="rotate") return "spin";
  if(s=="hello") return "wave";
  if(s=="run") return "walk";
  return s;
}
bool isKnownAction(const std::string& a){
  static const char* k[]={"idle","jump","walk","fall","spin","wave","sit",
                          "dance","shake","point","grow","shrink"};
  for(auto x:k) if(a==x) return true;
  return false;
}
double defaultDuration(const std::string& t){
  if(t=="jump")return 0.7; if(t=="fall")return 1.3; if(t=="spin")return 0.9;
  if(t=="wave")return 1.5; if(t=="sit")return 2.2; if(t=="walk")return 1.6;
  if(t=="dance")return 1.9; if(t=="shake")return 0.8; if(t=="point")return 1.2;
  if(t=="grow"||t=="shrink")return 1.6;
  return 1.0;
}
bool containsWord(const std::string& text,const std::string& word){
  std::string t=low(text),w=low(word);
  if(w.empty()) return false;
  size_t p=0;
  while((p=t.find(w,p))!=std::string::npos){
    bool left=p==0||!std::isalnum((unsigned char)t[p-1]);
    size_t e=p+w.size();
    bool right=e>=t.size()||!std::isalnum((unsigned char)t[e]);
    if(left&&right) return true;
    p++;
  }
  return false;
}
std::vector<std::string> castNames(const Value& script){
  std::vector<std::string> n;
  for(auto&c:script.at("cast").arr) n.push_back(c.s());
  return n;
}
int currentLine(const Value& script,double t,double* lineStart){
  double acc=0; auto lines=script.at("lines").arr;
  for(size_t i=0;i<lines.size();i++){
    double d=lineDur(lines[i].at("text").s());
    if(t<acc+d){ if(lineStart)*lineStart=acc; return (int)i; }
    acc+=d;
  }
  if(lineStart)*lineStart=acc;
  return lines.empty()?-1:(int)lines.size()-1;
}

static std::vector<std::string> resolveWho(const std::string& who,
    const std::string& speaker,const std::vector<std::string>& cast){
  if(who.empty()||who=="speaker"||who=="self") return {speaker};
  if(who=="all"||who=="everyone") return cast;
  if(who=="others"){ std::vector<std::string> o;
    for(auto&c:cast) if(c!=speaker) o.push_back(c); return o; }
  return {who};
}
static void addAction(std::vector<ActionEvent>& ev,const Value& a,
    const std::string& speaker,const std::vector<std::string>& cast,
    double lineStart,int line,const std::string& source,
    const std::string& whoOverride=""){
  std::string type,who=whoOverride; double delay=0,dur=0,height=0,dist=0;
  if(a.type==Value::Str) type=a.s();
  else { type=a.at("type").s(a.at("action").s());
    if(who.empty()) who=a.at("who").s();
    delay=a.at("delay").n(); dur=a.at("duration").n();
    height=a.at("height").n(); dist=a.at("distance").n(); }
  type=normalizeAction(type);
  if(type.empty()||type=="idle") return;
  for(auto&w:resolveWho(who,speaker,cast)){
    ActionEvent e; e.who=w; e.type=type; e.source=source; e.line=line;
    e.start=lineStart+delay;
    e.duration=dur>0?dur:defaultDuration(type);
    e.height=height; e.distance=dist;
    ev.push_back(e);
  }
}

std::vector<ActionEvent> collectEvents(const Value& script){
  std::vector<ActionEvent> ev;
  auto cast=castNames(script);
  std::vector<Value> rules;
  if(script.has("rule")) rules.push_back(script.at("rule"));
  for(auto&r:script.at("rules").arr) rules.push_back(r);
  double acc=0; auto lines=script.at("lines").arr;
  for(size_t i=0;i<lines.size();i++){
    const Value& l=lines[i];
    std::string speaker=l.at("speaker").s();
    std::string text=l.at("text").s();
    if(l.has("action")) addAction(ev,l.at("action"),speaker,cast,acc,(int)i,"line");
    for(auto&a:l.at("actions").arr) addAction(ev,a,speaker,cast,acc,(int)i,"line");
    if(l.at("react").type==Value::Obj)
      for(auto&[who,a]:l.at("react").obj)
        addAction(ev,a,speaker,cast,acc,(int)i,"react",who);
    for(auto&r:l.at("reactions").arr)
      addAction(ev,r,speaker,cast,acc,(int)i,"react",r.at("who").s());
    for(auto&r:rules){
      std::string word=r.at("trigger_word").s(r.at("word").s(r.at("trigger").s()));
      bool fire = word.empty() ? low(r.at("when").s())=="every_line"
                               : containsWord(text,word);
      if(fire){
        Value a=r;  // rule doubles as the action spec
        addAction(ev,a,speaker,cast,acc,(int)i,"rule",r.at("who").s("all"));
      }
    }
    acc+=lineDur(text);
  }
  std::sort(ev.begin(),ev.end(),
            [](const ActionEvent&a,const ActionEvent&b){return a.start<b.start;});
  return ev;
}

ActorState stateAt(const std::vector<ActionEvent>& events,const std::string& who,
                   double t,double baseX){
  ActorState st;
  for(auto&e:events){
    if(e.who!=who) continue;
    double local=t-e.start;
    if(local<0) continue;
    double p=clamp01(local/e.duration);       // progress 0..1
    bool active=local<e.duration;
    if(active) st.action=e.type;
    if(e.type=="jump"&&active){
      double h=e.height>0?e.height:1.15;
      st.y=std::max(st.y,4*h*p*(1-p));        // parabola, lands at p=1
      st.armUp=std::max(st.armUp,std::sin(M_PI*p));
    } else if(e.type=="walk"){
      double dist=e.distance!=0?e.distance:(baseX>0.1?-0.9:baseX<-0.1?0.9:0.9);
      st.dx+=dist*smooth(p);                  // position persists after
      if(active){ st.walk=std::max(st.walk,std::sin(M_PI*p));
                  st.y=std::max(st.y,std::abs(std::sin(local*9))*0.06); }
    } else if(e.type=="fall"&&active){
      double down=smooth(p/0.3), up=smooth((p-0.72)/0.28);
      double dir=baseX>0.1?-1:1;  // fall toward centre, stays in frame
      if(std::abs(st.tilt)<1.2*down*(1-up)) st.tilt=dir*1.2*down*(1-up);
      st.armUp=std::max(st.armUp,down*(1-up));
    } else if(e.type=="spin"&&active){
      st.rotY+=2*M_PI*smooth(p);
      st.y=std::max(st.y,std::sin(M_PI*p)*0.25);
    } else if(e.type=="wave"&&active){
      st.wave=std::max(st.wave,std::sin(M_PI*clamp01(p*1.15)));
    } else if(e.type=="sit"&&active){
      st.sit=std::max(st.sit,smooth(p/0.25)*(1-smooth((p-0.8)/0.2)));
    } else if(e.type=="dance"&&active){
      st.y=std::max(st.y,std::abs(std::sin(local*7))*0.22);
      st.rotY+=std::sin(local*3.5)*0.5;
      st.armUp=std::max(st.armUp,0.7+0.3*std::sin(local*7));
      st.shake=std::max(st.shake,0.4);
    } else if(e.type=="shake"&&active){
      st.shake=std::max(st.shake,std::sin(M_PI*p));
    } else if(e.type=="point"&&active){
      st.wave=std::max(st.wave,-std::sin(M_PI*p));  // negative = point, no wave
    } else if((e.type=="grow"||e.type=="shrink")&&active){
      double target=e.type=="grow"?1.45:0.6;
      st.scale*=1+(target-1)*std::sin(M_PI*p);
    }
  }
  return st;
}
std::map<std::string,ActorState> statesAt(const Value& script,double t){
  auto ev=collectEvents(script); auto cast=castNames(script);
  std::map<std::string,ActorState> out; int n=(int)cast.size();
  for(int i=0;i<n;i++){
    double baseX=n==1?0:(i-(n-1)/2.0)*1.55;
    out[cast[i]]=stateAt(ev,cast[i],t,baseX);
  }
  return out;
}
}  // namespace viclite
