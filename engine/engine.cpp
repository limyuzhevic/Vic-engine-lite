#include "engine.hpp"
#include "audio.hpp"
#include "renderer.hpp"
#include "logic.hpp"
#include "viccpp.hpp"
#include <chrono>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <iostream>

namespace viclite {
int renderCmd(const std::string& scriptPath,const std::string& out,int fps,
              const std::string& quality,int threads,const std::string& renderer,
              const VoiceOpts& voice,const OutputConfig& outputIn){
  Value script=vjson::parse(readFile(scriptPath));
  // Resolution: CLI > script "fullscreen"/"resolution"/"width"+"height".
  OutputConfig output=outputIn;
  bool cliSize = output.width!=W || output.height!=H;
  if(!cliSize){
    if(script.at("fullscreen").b){ output.width=1080; output.height=1920; }
    const Value& res=script.at("resolution");
    if(res.type==Value::Arr && res.arr.size()>=2){
      output.width=(int)res.arr[0].n(); output.height=(int)res.arr[1].n();
    } else if(res.type==Value::Str){
      int w=0,h=0; if(std::sscanf(res.s().c_str(),"%dx%d",&w,&h)==2){ output.width=w; output.height=h; }
    }
    if(script.has("width")) output.width=(int)script.at("width").n(output.width);
    if(script.has("height")) output.height=(int)script.at("height").n(output.height);
  }
  if(output.width<180||output.width>2160||output.height<320||output.height>3840||
     output.width%2||output.height%2){
    std::cerr<<"resolution must be even, 180x320..2160x3840 (got "
             <<output.width<<"x"<<output.height<<")\n"; return 1;
  }
  fs::create_directories(fs::path(out).parent_path().empty()?".":fs::path(out).parent_path());
  std::string wav=out+".wav";
  if(voice.mode=="kokoro"){
    if(!writeKokoroWav(scriptPath,script,wav,voice)){
      std::cout<<"⚠️ Kokoro voice not ready (sh voice/setup.sh) — blip voice fallback\n";
      writeBlipWav(script,wav);
    }
  } else writeBlipWav(script,wav);
  std::string cmd="ffmpeg -y -f rawvideo -pix_fmt rgb24 -s "+std::to_string(output.width)+"x"+std::to_string(output.height)+
    " -r "+std::to_string(fps)+" -i - -i '"+wav+"' -c:v libx264 -profile:v high -pix_fmt yuv420p -crf 19 -preset veryfast -c:a aac -shortest -movflags +faststart '"+out+"' 2>/dev/null";
  FILE* ff=popen(cmd.c_str(),"w"); if(!ff){std::cerr<<"ffmpeg not found\n";return 1;}
  int frames=(int)(totalDur(script)*fps);
  auto rt0=std::chrono::steady_clock::now();
  if(renderer=="old"){
    for(int f=0;f<frames;f++){ Canvas cv=frame(script,(double)f/fps,output); fwrite(cv.buf.data(),1,cv.buf.size(),ff); }
  } else {  // VicCpp core render engine (default)
    viccpp::Renderer r(viccpp::parseQuality(quality),threads,output);
    for(int f=0;f<frames;f++){ Canvas cv=r.frame(script,(double)f/fps); fwrite(cv.buf.data(),1,cv.buf.size(),ff); }
    std::cout<<"⚙️ VicCpp "<<viccpp::qualityName(r.quality())<<", "<<r.stats().threads
             <<" threads, "<<r.stats().ssaa<<"x SSAA, "<<r.stats().trisDrawn<<" tris/frame\n";
  }
  double renderSec=std::chrono::duration<double>(std::chrono::steady_clock::now()-rt0).count();
  std::cout<<"⏱️ rendered in "<<renderSec<<"s\n";
  int code=pclose(ff);
  if(code!=0){std::cerr<<"ffmpeg failed\n";return 1;}
  std::cout<<"✅ "<<out<<" "<<totalDur(script)<<"s "<<frames<<" frames @ "<<fps
           <<"fps "<<output.width<<"x"<<output.height
           <<" full-screen, captions burned in\n"; return 0;
}
int createCmd(const std::string& kind,const std::string& name,const std::string& desc){
  std::string low=desc; for(auto&c:low)c=std::tolower((unsigned char)c);
  auto has=[&](const char* k){return low.find(k)!=std::string::npos;};
  std::string folder=(kind=="creature"?"characters":kind+"s");
  fs::path dir=rootDir()/"library"/folder; fs::create_directories(dir);
  fs::path file=dir/(name+".json"); std::ofstream o(file);
  if(kind=="character"||kind=="creature"){
    std::string torso=has("dragon")?"#2b9348":has("pink")?"#ff5d8f":has("robot")?"#adb5bd":"#2ec4b6";
    o<<"{\"skin\":\"#f5cd30\",\"torso\":\""<<torso<<"\",\"legs\":\"#4361ee\",\"hair\":\"#3a2a1a\"";
    if(has("dragon")) o<<",\"creature\":\"dragon\"";
    o<<",\"desc\":\""<<vjson::esc(desc)<<"\"}\n";
  } else if(kind=="set"){
    std::string sky=has("night")?"#1b263b":has("lava")?"#7f1d1d":"#7ec8ff";
    std::string ground=has("snow")?"#e0fbfc":has("lava")?"#3d405b":"#58b368";
    o<<"{\"name\":\""<<vjson::esc(name)<<"\",\"sky\":[\""<<sky<<"\",\"#dff4ff\"],\"ground\":\""<<ground
     <<"\",\"props\":[{\"kind\":\"house\",\"x\":-3,\"z\":2.5,\"color\":\"#f4a261\",\"roof\":\"#c1121f\"},"
       "{\"kind\":\"tree\",\"x\":2.4,\"z\":0.5}],\"desc\":\""<<vjson::esc(desc)<<"\"}\n";
  } else { std::cerr<<"kind: character|creature|set\n"; return 1; }
  std::cout<<"✨ Created + saved "<<file.string()<<" (reuse by name: "<<name<<")\n"; return 0;
}
int logicCmd(const std::string& scriptPath,double at){
  Value script=vjson::parse(readFile(scriptPath));
  auto ev=collectEvents(script);
  std::cout<<"🎬 "<<script.at("title").s()<<" — "<<ev.size()<<" action(s)\n";
  for(auto&e:ev){
    std::cout<<"  t="<<e.start<<"s line "<<(e.line+1)<<" "<<e.who<<" -> "<<e.type
             <<" ("<<e.duration<<"s, "<<e.source<<")";
    if(!isKnownAction(e.type)) std::cout<<"  ⚠️ unknown action";
    std::cout<<"\n";
  }
  if(at>=0) for(auto&[name,st]:statesAt(script,at))
    std::cout<<"  @"<<at<<"s "<<name<<": "<<st.action<<" y="<<st.y
             <<" dx="<<st.dx<<" rotY="<<st.rotY<<" tilt="<<st.tilt
             <<" sit="<<st.sit<<" wave="<<st.wave<<"\n";
  return 0;
}
int previewCmd(const std::string& scriptPath,const std::string& out){
  Value script=vjson::parse(readFile(scriptPath));
  Value set=loadSet(scriptSetName(script));
  auto cast=loadCast(castNames(script));
  std::string castJson="{"; bool first=true;
  for(auto&[name,ch]:cast){ if(!first)castJson+=","; first=false;
    castJson+="\""+name+"\":"+toJson(ch); }
  castJson+="}";
  fs::path parent=fs::path(out).parent_path();
  if(!parent.empty()) fs::create_directories(parent);
  std::ofstream o(out);
  o<<"{\"script\":"<<toJson(script)<<",\"set\":"<<toJson(set)
   <<",\"cast\":"<<castJson<<"}\n";
  std::cout<<"✅ Three.js scene -> "<<out
           <<"\n   Serve + open:  python3 -m http.server 8000"
           <<"\n   then http://localhost:8000/preview/\n";
  return 0;
}
}  // namespace viclite
