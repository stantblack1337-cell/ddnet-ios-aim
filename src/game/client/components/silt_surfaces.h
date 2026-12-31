// Surface equations ported from the user-supplied ImAI-main/examples/silt/src/main.cpp.
// This is renderer-independent menu artwork; it does not read or alter game state.
#ifndef GAME_CLIENT_COMPONENTS_SILT_SURFACES_H
#define GAME_CLIENT_COMPONENTS_SILT_SURFACES_H
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
namespace SiltSurface {
using C = uint32_t;
using Pixels = std::vector<C>;
constexpr int W = 1256, H = 624;
constexpr C Rgba(int R,int G,int B,int A) { return uint32_t(R) | uint32_t(G)<<8 | uint32_t(B)<<16 | uint32_t(A)<<24; }
#define IM_COL32(R,G,B,A) Rgba(R,G,B,A)
constexpr C white = IM_COL32(247,245,240,255);
inline C alpha(C c,int a){return (c&0xffffff)|(C(std::clamp(a,0,255))<<24);}
inline int byteAt(C c,int k){return (c>>k)&255;}
inline C mix(C a,C b,float u){
 u=std::clamp(u,0.f,1.f);
 auto ch=[&](int k){return int(byteAt(a,k)*(1-u)+byteAt(b,k)*u+.5f);};
 return IM_COL32(ch(0),ch(8),ch(16),255);
}
inline int pos(int x,int y){return std::clamp(y,0,H-1)*W+std::clamp(x,0,W-1);}
inline C sample(const Pixels& p,float x,float y){
 int a=int(floorf(x)),b=int(floorf(y));
 C u=mix(p[pos(a,b)],p[pos(a+1,b)],x-a);
 C v=mix(p[pos(a,b+1)],p[pos(a+1,b+1)],x-a);
 return mix(u,v,y-b);
}
inline void blur(Pixels& src,bool horiz,int radius){
 Pixels dst(W*H);
 for(int j=0;j<(horiz?H:W);j++){
  int sum[3]={};int len=2*radius+1;
  auto add=[&](int k,int sign){C c=src[horiz?pos(k,j):pos(j,k)];for(int t=0;t<3;t++)sum[t]+=sign*byteAt(c,t*8);};
  for(int k=-radius;k<=radius;k++)add(k,1);
  for(int i=0;i<(horiz?W:H);i++){
   dst[horiz?pos(i,j):pos(j,i)]=IM_COL32(sum[0]/len,sum[1]/len,sum[2]/len,255);
   add(i-radius,-1);add(i+radius+1,1);
  }
 }
 src.swap(dst);
}
inline std::array<Pixels,4> Generate() {
 std::array<Pixels,4> Output;
 Pixels bg(W*H);
 unsigned seed=741;
 for(int y=0;y<H;y++)for(int x=0;x<W;x++){
  float u=x/float(W),v=y/float(H);
  float q=.48f+.27f*sinf(u*6.6f+v*1.3f)+.19f*cosf(v*4+u*3);
  C c=mix(0xff171310,0xff675245,q);
  for(int i=0;i<6;i++){
   float z=v-.16f*i-.12f-.24f*sinf(4*u+i*.96f)-.15f*cosf(5.1f*u+1.6f);
   if(z<-.0015f)continue;
   C previous=c;
   float t=expf(-z*(4+i*.9f));
   float silk=.83f+.1f*sinf(z*60+u*4)+.04f*cosf(z*550+u*12)+.025f*sinf(z*980);
   c=mix(0xff17120f,(i%3==0)?0xff94d6ff:(i%3==1?0xff4169af:0xffaba69b),t*silk);
   if(z<.002f)c=mix(c,white,.23f);
   c=mix(previous,c,(z+.0015f)*333);
  }
  seed=seed*1664525u+1013904223u;
  c=mix(c,(seed>>16)&1?white:0xff000000,((seed>>22)&255)/9200.f);
  bg[pos(x,y)]=c;
 }
 Output[0] = bg;
 Pixels soft=bg;for(int pass=0;pass<3;pass++){blur(soft,true,9);blur(soft,false,9);}
 for(int m=0;m<3;m++){
  Pixels out(W*H);
  for(int y=0;y<H;y++)for(int x=0;x<W;x++){
   float px=x+.5f-472,py=y+.5f-312;
   float ax=std::max(fabsf(px)-422,0.f),ay=std::max(fabsf(py)-218,0.f);
   float norm=sqrtf(ax*ax+ay*ay),d=18-norm;
   // Reuse the otherwise empty right-hand part of the glass atlas for the HUD.
   if(d<=0){
      if(m==1 && x>=925)out[y*W+x]=mix(soft[y*W+x],IM_COL32(13,13,16,255),.735f);
      continue;
   }
   float nx=copysignf(ax,px)/std::max(norm,.001f),ny=copysignf(ay,py)/std::max(norm,.001f);
   float t=d/18,shift=56*t*(1-t)*(1-t);
   float sx=x-nx*shift,sy=y-ny*shift;
   C c=IM_COL32(21,22,23,255);
   if(m==1){
    c=mix(sample(soft,sx,sy),sample(bg,sx,sy),.035f+.38f*(1-t));
    c=mix(c,IM_COL32(12,13,16,255),.58f+.16f*t);
    c=mix(c,white,(.05f+.14f*std::max(0.f,-nx*.38f-ny*.75f))*expf(-d*.34f));
   }
   if(m==2)c=mix(IM_COL32(19,19,21,255),IM_COL32(55,49,43,255),.72f-y*.001f+x*.00016f);
   out[pos(x,y)]=alpha(c,int(std::min(1.f,d)*255));
  }
  Output[m + 1] = std::move(out);
 }
 return Output;
}
#undef IM_COL32
}
#endif
