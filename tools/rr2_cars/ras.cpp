// tri soup rasteriser. input: verts (n,16): clip-space xyzw? we do world pos + normal + uv ; draws
#include <cmath>
#include <vector>
#include <algorithm>
#include <cstdint>
struct Draw{int first,count,tex,kind,w,h;const uint8_t*rgba;const uint8_t*mask;};
struct V{float p[3],n[3],uv[2];};
static float smooth(float a,float b,float x){x=std::min(1.f,std::max(0.f,(x-a)/(b-a)));return x*x*(3-2*x);}
static void env(const float*r,float*o){ // y down
  float u=-r[1]; float hor=smooth(-0.05f,0.06f,u); float az=std::atan2(r[0],r[2]);
  float sky=0.35f+0.65f*smooth(0.0f,0.9f,u);
  float b=(u>0.02f&&u<0.12f+0.05f*std::sin(az*7)+0.05f*std::sin(az*17))?0.12f:sky;
  float st=smooth(0.72f,0.76f,u)*(1-smooth(0.9f,0.93f,u));
  for(int c=0;c<3;c++){float g[3]={.16f,.15f,.14f},s[3]={.85f,.93f,1.f};o[c]=g[c]*(1-hor)+hor*(b*s[c]+st*.8f);}
}
extern "C" void render(const V*v,const uint32_t*idx,const Draw*d,int nd,const float*m/*view 3x4*/,float f,int W,int H,const float*paint,int mode,float*col){
  std::vector<float> z(W*H,1e30f);
  float L[3]={-0.45f,-0.75f,0.48f};
  for(int k=0;k<nd;k++)for(int t=d[k].first;t<d[k].first+d[k].count;t+=3){
    float s[3][3];const V*q[3];bool bad=false;
    for(int i=0;i<3;i++){q[i]=v+idx[t+i];float c[3];for(int a=0;a<3;a++)c[a]=m[a*4]*q[i]->p[0]+m[a*4+1]*q[i]->p[1]+m[a*4+2]*q[i]->p[2]+m[a*4+3];
      if(c[2]<1)bad=true;s[i][0]=W*.5f+f*c[0]/c[2];s[i][1]=H*.5f+f*c[1]/c[2];s[i][2]=1/c[2];}
    if(bad)continue;
    float A=(s[1][0]-s[0][0])*(s[2][1]-s[0][1])-(s[2][0]-s[0][0])*(s[1][1]-s[0][1]);if(std::fabs(A)<1e-6f)continue;
    int x0=std::max(0,(int)std::floor(std::min({s[0][0],s[1][0],s[2][0]}))),x1=std::min(W-1,(int)std::ceil(std::max({s[0][0],s[1][0],s[2][0]})));
    int y0=std::max(0,(int)std::floor(std::min({s[0][1],s[1][1],s[2][1]}))),y1=std::min(H-1,(int)std::ceil(std::max({s[0][1],s[1][1],s[2][1]})));
    for(int y=y0;y<=y1;y++)for(int x=x0;x<=x1;x++){
      float X=x+.5f,Y=y+.5f;
      float w0=((s[1][0]-X)*(s[2][1]-Y)-(s[2][0]-X)*(s[1][1]-Y))/A,w1=((s[2][0]-X)*(s[0][1]-Y)-(s[0][0]-X)*(s[2][1]-Y))/A,w2=1-w0-w1;
      if(w0<0||w1<0||w2<0)continue;
      float iz=w0*s[0][2]+w1*s[1][2]+w2*s[2][2],zz=1/iz;int o=y*W+x;if(zz>z[o]*(1+1e-6f)+0.001f)continue;
      float b[3]={w0*s[0][2]*zz,w1*s[1][2]*zz,w2*s[2][2]*zz};float n[3],p[3],uv[2];
      for(int a=0;a<3;a++){n[a]=p[a]=0;for(int i=0;i<3;i++){n[a]+=b[i]*q[i]->n[a];p[a]+=b[i]*q[i]->p[a];}}
      for(int a=0;a<2;a++){uv[a]=0;for(int i=0;i<3;i++)uv[a]+=b[i]*q[i]->uv[a];}
      float nl=std::sqrt(n[0]*n[0]+n[1]*n[1]+n[2]*n[2])+1e-9f;for(float&c:n)c/=nl;
      float tc[4]={180,180,180,255},mk=0;
      if(d[k].rgba&&mode!=1){float U=uv[0]*d[k].w-.5f,VV=uv[1]*d[k].h-.5f;int iu=(int)std::floor(U),iv=(int)std::floor(VV);float fu=U-iu,fv=VV-iv;for(float&c:tc)c=0;
        for(int j=0;j<4;j++){int a=((iu+(j&1))%d[k].w+d[k].w)%d[k].w,c=((iv+(j>>1))%d[k].h+d[k].h)%d[k].h;float w=((j&1)?fu:1-fu)*((j>>1)?fv:1-fv);const uint8_t*T=d[k].rgba+4*(c*d[k].w+a);for(int e=0;e<4;e++)tc[e]+=w*T[e];if(d[k].mask)mk+=w*d[k].mask[c*d[k].w+a];}}
      float al=tc[3]/255;if(mode==1&&(d[k].kind==4||d[k].kind==5))continue;if(mode==1)al=1;
      if(al<=0.004f)continue;
      float cam[3];for(int a=0;a<3;a++)cam[a]=-(m[a]*m[3]+m[4+a]*m[7]+m[8+a]*m[11]);
      float e[3],el=0;for(int a=0;a<3;a++){e[a]=p[a]-cam[a];el+=e[a]*e[a];}el=std::sqrt(el);for(float&c:e)c/=el;
      float nd2=e[0]*n[0]+e[1]*n[1]+e[2]*n[2];float ns=1; if(mode==2&&nd2>0)ns=1;
      float r[3];for(int a=0;a<3;a++)r[a]=e[a]-2*nd2*n[a];
      float dl=std::max(0.f,ns*(n[0]*L[0]+n[1]*L[1]+n[2]*L[2]));float lit=.5f+.6f*dl;float ev[3];env(r,ev);
      float fr=0.13f+0.55f*std::pow(1-std::min(1.f,std::fabs(nd2)),4.f);
      int K=d[k].kind;float out[3];bool refl=(K==0||K==3||K==8||K==1);if(K==1)fr*=.6f;
      for(int a=0;a<3;a++){float c=tc[a]/255+mk/255*paint[a];if(mode==1)c=(K==6||K==7)?.25f:.6f;if(mode==3){out[a]=n[a]*.5f+.5f;continue;}
        out[a]=(K==4||K==5)?c:c*lit+(refl?fr*ev[a]:0);}
      if(K==5){for(int a=0;a<3;a++)col[o*3+a]+=out[a]*al;continue;}
      for(int a=0;a<3;a++)col[o*3+a]=col[o*3+a]*(1-al)+out[a]*al;
      if(K!=4&&K!=8&&K!=3&&al>0.25f)z[o]=std::min(z[o],zz);
    }}
}
