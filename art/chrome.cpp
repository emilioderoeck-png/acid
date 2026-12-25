// Shades the chrome rim: inflate the mask (Poisson), ripple it like poured metal, reflect a studio.
// usage: chrome W H S shape.bin out_rgb.bin
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>
using std::vector;

struct Grid { int w, h; vector<float> v; Grid(int W=0,int H=0):w(W),h(H),v((size_t)W*H,0.f){}
  float& at(int x,int y){return v[(size_t)y*w+x];} float at(int x,int y)const{return v[(size_t)y*w+x];}
  float bil(float x,float y)const{ x=std::clamp(x,0.f,w-1.001f); y=std::clamp(y,0.f,h-1.001f); int i=(int)x,j=(int)y; float fx=x-i,fy=y-j;
    return (at(i,j)*(1-fx)+at(i+1,j)*fx)*(1-fy)+(at(i,j+1)*(1-fx)+at(i+1,j+1)*fx)*fy; } };

// -lap(u) = f inside mask, u = 0 outside (cell-centred multigrid)
static void smooth(Grid&u,const Grid&f,const vector<uint8_t>&m,float h2,int its){
  for(int it=0;it<its;++it) for(int c=0;c<2;++c) for(int y=1;y<u.h-1;++y) for(int x=1+((y+c)&1);x<u.w-1;x+=2){
    size_t i=(size_t)y*u.w+x; if(!m[i]) continue;
    float s=u.v[i-1]+u.v[i+1]+u.v[i-u.w]+u.v[i+u.w];
    u.v[i]+=1.5f*((s+h2*f.v[i])*0.25f-u.v[i]); } }
static void solve(Grid&u,const Grid&f,const vector<uint8_t>&m,float h2){
  if(u.w>40&&u.h>24){
    int W=(u.w+1)/2,H=(u.h+1)/2; Grid cu(W,H),cf(W,H); vector<uint8_t> cm((size_t)W*H,0);
    for(int y=0;y<H;++y)for(int x=0;x<W;++x){int n=0;float s=0;for(int j=0;j<2;++j)for(int i=0;i<2;++i){int X=std::min(2*x+i,u.w-1),Y=std::min(2*y+j,u.h-1);if(m[(size_t)Y*u.w+X]){n++;s+=f.at(X,Y);}}
      cm[(size_t)y*W+x]=n>=2; cf.at(x,y)=n?s/n:0;}
    solve(cu,cf,cm,h2*4);
    for(int y=0;y<u.h;++y)for(int x=0;x<u.w;++x) if(m[(size_t)y*u.w+x]) u.at(x,y)=cu.bil(x*0.5f-0.25f,y*0.5f-0.25f);
  }
  smooth(u,f,m,h2,60);
}
static float hashf(int x,int y){uint32_t h=(uint32_t)x*374761393u+(uint32_t)y*668265263u; h=(h^(h>>13))*1274126177u; return ((h^(h>>16))&0xffffff)/16777215.f;}
static float vn(float x,float y){int i=(int)std::floor(x),j=(int)std::floor(y);float fx=x-i,fy=y-j;fx=fx*fx*(3-2*fx);fy=fy*fy*(3-2*fy);
  return ((hashf(i,j)*(1-fx)+hashf(i+1,j)*fx)*(1-fy)+(hashf(i,j+1)*(1-fx)+hashf(i+1,j+1)*fx)*fy)*2-1;}
static float fbm(float x,float y){return vn(x,y)*0.66f+vn(x*2.03f+17,y*2.03f+5)*0.26f+vn(x*4.1f+3,y*4.1f+41)*0.08f;}
static float sm(float a,float b,float x){float t=std::clamp((x-a)/(b-a),0.f,1.f);return t*t*(3-2*t);}

// studio seen in the mirror: e = elevation (+ up), a = azimuth (+ right)
static float studio(float e,float a){
  static const float K[][2]={{-1.00f,.30f},{-.86f,.92f},{-.70f,.84f},{-.60f,.30f},{-.44f,.07f},{-.27f,.03f},{-.22f,.80f},{-.16f,.34f},{-.12f,.02f},
    {-.05f,.012f},{-.01f,1.0f},{.14f,.92f},{.30f,.60f},{.42f,.30f},{.49f,.18f},{.54f,1.0f},{.64f,.93f},{.72f,.62f},{.77f,.14f},{.84f,.06f},{.90f,.92f},{.95f,.30f},{1.0f,.08f}};
  const int n=sizeof(K)/sizeof(K[0]); float v=K[n-1][1];
  if(e<=K[0][0]) v=K[0][1]; else for(int i=1;i<n;++i) if(e<K[i][0]){float t=(e-K[i-1][0])/(K[i][0]-K[i-1][0]); v=K[i-1][1]+(K[i][1]-K[i-1][1])*t; break;}
  // tall strip lights and black flags to the sides
  v=std::max(v, sm(.58f,.66f,-a)*(1-sm(.74f,.80f,-a))*0.98f);
  v*=1-0.93f*sm(.33f,.40f,-a)*(1-sm(.49f,.56f,-a));
  v=std::max(v, sm(.68f,.70f,a)*(1-sm(.76f,.84f,a))*0.92f);
  v*=1-0.95f*sm(.42f,.45f,a)*(1-sm(.58f,.62f,a));
  return v;
}

int main(int argc,char**argv){
  if(argc<6) return 1;
  int W=atoi(argv[1]),H=atoi(argv[2]); float S=(float)atof(argv[3]);
  vector<uint8_t> m((size_t)W*H); FILE*fi=fopen(argv[4],"rb"); if(!fi||fread(m.data(),1,m.size(),fi)!=m.size()) return 2; fclose(fi);
  for(auto&c:m) c=c>127;
  Grid u(W,H),f(W,H); for(auto&c:f.v) c=4.f; solve(u,f,m,1.f);
  // height in base units
  Grid z(W,H); for(size_t i=0;i<z.v.size();++i) z.v[i]=std::sqrt(std::max(u.v[i],0.f))/S;
  // poured-metal ripples
  Grid zz=z;
  for(int y=0;y<H;++y) for(int x=0;x<W;++x){ size_t i=(size_t)y*W+x; if(!m[i]) continue;
    float X=x/S,Y=y/S,h=z.v[i];
    float body=sm(3.f,26.f,h);
    auto field=[&](float U,float V,float&swell,float&fold){
      float wx=fbm(U/130.f+9,V/70.f)*55.f, wy=fbm(U/150.f,V/80.f+31)*30.f;
      swell=fbm((U+wx)/120.f,(V+wy)/34.f);
      fold =fbm((U+wx*1.6f)/240.f+4,(V+wy*1.4f)/24.f+2); };
    float swell,fold; field(X,Y,swell,fold);
    float round=1-sm(70.f,250.f,X);                               // round end: flow follows the curve
    if(round>0){ float s2,f2; float dx=X-215,dy=Y-298; float ang=std::atan2(dy,-dx);
      field(ang*95.f,std::sqrt(dx*dx*0.8f+dy*dy*1.25f)*0.75f,s2,f2); s2*=0.6f; f2*=0.6f; swell+=(s2-swell)*round; fold+=(f2-fold)*round; }
    float ridge=std::exp(-std::pow((fold-0.05f)*5.0f,2.f));
    float lip  =std::sin(h*0.11f+fbm(X/160.f,Y/90.f+7)*3.0f);       // ripples that follow the outline
    zz.v[i]=h*0.95f + body*(swell*8.0f + ridge*2.4f + lip*0.8f);
  }
  { // pull the surface sideways where the pour splits into streaks, so no crease crosses the flow
    const Grid copy=zz;
    for(int x=0;x<W;++x){ const float t=sm(760.f,880.f,x/S); if(t<=0) continue;
      const float sg=18.f*S*t+0.01f; const int r=(int)(sg*2.2f); vector<float> k(2*r+1); for(int i=-r;i<=r;++i)k[i+r]=std::exp(-0.5f*i*i/(sg*sg));
      for(int y=0;y<H;++y){ if(!m[(size_t)y*W+x]) continue; float a=0,n=0;
        for(int i=-r;i<=r;i+=2){int X=x+i; if(X<0||X>=W||!m[(size_t)y*W+X])continue; a+=k[i+r]*copy.at(X,y); n+=k[i+r];}
        if(n>0) zz.at(x,y)=a/n; } } }
  { // melt: masked gaussian on the height
    const float sg=1.7f*S; const int r=(int)(sg*2.2f); vector<float> k(2*r+1); for(int i=-r;i<=r;++i)k[i+r]=std::exp(-0.5f*i*i/(sg*sg));
    Grid t(W,H);
    for(int pass=0;pass<2;++pass){ const Grid&src=pass?t:zz; Grid&dst=pass?zz:t; const Grid copy=src;
      for(int y=0;y<H;++y)for(int x=0;x<W;++x){ if(!m[(size_t)y*W+x]){dst.at(x,y)=0;continue;} float s=0,n=0;
        for(int i=-r;i<=r;i++){int X=pass?x:x+i,Y=pass?y+i:y; if(X<0||Y<0||X>=W||Y>=H)continue; float z0=copy.at(X,Y); s+=k[i+r]*z0; n+=k[i+r];}
        dst.at(x,y)=s/n; } } }
  vector<uint8_t> out((size_t)W*H*3,0);
  const int d=std::max(1,(int)std::lround(S*0.7f));
  for(int y=0;y<H;++y) for(int x=0;x<W;++x){ size_t i=(size_t)y*W+x; if(!m[i]) continue;
    int x0=std::max(x-d,0),x1=std::min(x+d,W-1),y0=std::max(y-d,0),y1=std::min(y+d,H-1);
    float gx=(zz.at(x1,y)-zz.at(x0,y))*S/(2*d), gy=(zz.at(x,y1)-zz.at(x,y0))*S/(2*d);
    gx=std::clamp(gx,-7.f,7.f); gy=std::clamp(gy,-7.f,7.f);
    float nl=1.f/std::sqrt(gx*gx+gy*gy+1), nx=-gx*nl, ny=-gy*nl, nz=nl;
    float rx=2*nz*nx, ry=-2*nz*ny;                                 // ry up
    float X=x/S,Y=y/S;
    float e=ry+0.13f + fbm(X/150.f+3,Y/55.f)*0.20f + fbm(X/110.f,Y/36.f+11)*0.035f;
    float a=rx + fbm(X/150.f+21,Y/110.f)*0.22f;
    float v=studio(std::clamp(e,-1.f,1.f),a);
    v*=0.30f+0.70f*sm(0.10f,0.42f,nz);
    // hard point lights
    auto spec=[&](float lx,float ly,float lz,float p){float l=std::sqrt(lx*lx+ly*ly+lz*lz);float hx=lx/l,hy=ly/l,hz=lz/l+1;float hl=std::sqrt(hx*hx+hy*hy+hz*hz);
      return std::pow(std::max(0.f,(nx*hx+(-ny)*hy+nz*hz)/hl),p);};
    v+=spec(-0.55f,0.75f,0.45f,140.f)*1.2f + spec(0.7f,0.25f,0.5f,260.f)*0.8f;
    // film curve: deep blacks, hard whites
    v=std::clamp(v,0.f,1.25f);
    float c=std::clamp((v-0.5f)*1.16f+0.5f,0.f,1.f);
    c=c*c*(3-2*c)*0.45f+c*0.55f;
    float r=0.012f+c*0.975f, g=0.015f+c*0.980f, b=0.021f+c*0.984f;
    float dn=(hashf(x,y)-0.5f)/255.f;
    out[3*i]=(uint8_t)std::clamp((r+dn)*255.f+0.5f,0.f,255.f);
    out[3*i+1]=(uint8_t)std::clamp((g+dn)*255.f+0.5f,0.f,255.f);
    out[3*i+2]=(uint8_t)std::clamp((b+dn)*255.f+0.5f,0.f,255.f);
  }
  FILE*fo=fopen(argv[5],"wb"); fwrite(out.data(),1,out.size(),fo); fclose(fo); return 0;
}
