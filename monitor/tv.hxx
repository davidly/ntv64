#pragma once
#include <cmath>
#include <vector>

// The cabinet is a cached translucent overlay. Only the C64 texture
// changes as BASIC runs. Coordinates are in the TV's logical space.
namespace tv {
constexpr int W=1500,H=984;
constexpr SDL_Rect tube{84,84,1152,816};
constexpr int panel=1371;
constexpr int knobs[]={196,389};
static int level[2]={};
static bool visible=true;
using Color=uint32_t;
static Color tint(Color c,float gain,float bias=0) {
    auto channel=[&](int n){return int(std::clamp(((c>>n)&255)*gain+bias,0.f,255.f));};
    return (channel(16)<<16)|(channel(8)<<8)|channel(0);
}
// Lettering adapted from ntvao/sanyo's 5x7 font.
static const uint8_t glyph[64][5]={
    {0,0,0,0,0},{0,0,95,0,0},{0,7,0,7,0},{20,127,20,127,20},
    {36,42,127,42,18},{35,19,8,100,98},{54,73,85,34,80},{0,0,7,0,0},
    {0,28,34,65,0},{0,65,34,28,0},{20,8,62,8,20},{8,8,62,8,8},
    {0,80,48,0,0},{8,8,8,8,8},{0,96,96,0,0},{32,16,8,4,2},
    {62,81,73,69,62},{0,66,127,64,0},{66,97,81,73,70},{33,65,69,75,49},
    {24,20,18,127,16},{39,69,69,69,57},{60,74,73,73,48},{1,113,9,5,3},
    {54,73,73,73,54},{6,73,73,41,30},{0,54,54,0,0},{0,86,54,0,0},
    {8,20,34,65,0},{20,20,20,20,20},{0,65,34,20,8},{2,1,81,9,6},
    {62,65,93,85,30},{126,9,9,9,126},{127,73,73,73,54},{62,65,65,65,34},
    {127,65,65,34,28},{127,73,73,73,65},{127,9,9,9,1},{62,65,73,73,122},
    {127,8,8,8,127},{0,65,127,65,0},{32,64,65,63,1},{127,8,20,34,65},
    {127,64,64,64,64},{127,2,12,2,127},{127,4,8,16,127},{62,65,65,65,62},
    {127,9,9,9,6},{62,65,81,33,94},{127,9,25,41,70},{70,73,73,73,49},
    {1,1,127,1,1},{63,64,64,64,63},{31,32,64,32,31},{63,64,56,64,63},
    {99,20,8,20,99},{7,8,112,8,7},{97,81,73,69,67},{0,127,65,65,0},
    {2,4,8,16,32},{0,65,65,127,0},{4,2,1,2,4},{64,64,64,64,64}
};
struct Cabinet {
    std::vector<Color> data=std::vector<Color>(W*H);
    void dot(int x,int y,Color color,unsigned alpha=255) {
        data[y*W+x]=(alpha<<24)|color;
    }
    void box(int x,int y,int w,int h,Color c) {
        for (int j=y;j<y+h;++j)
            std::fill_n(data.begin()+j*W+x,w,c|0xff000000u);
    }
    void label(int x,int y,const char *s,int scale,Color c) {
        x-=(strlen(s)*6-1)*scale/2;
        for (;*s;++s,x+=6*scale)
            for (int i=0;i<5;++i)
                for (int j=0;j<7;++j)
                    if (glyph[*s-32][i]&(1<<j)) box(x+i*scale,y+j*scale,scale,scale,c);
    }
    void dial(int n,const char *title) {
        int cy=knobs[n];
        for (int j=-80;j<=80;++j) for (int i=-80;i<=80;++i) {
            float r=std::hypot(i,j),a=std::atan2(float(i),float(-j));
            float light=std::cos(a+.6f);
            Color c;
            if (r<47) c=tint(0xaaa59b,1+.20*std::cos(2*a+.8)+.04*std::sin(4*r));
            else if (r<50) c=tint(0xeae1cc,.7+.3*light);
            else if (r<58) c=tint(0x393833,.85+.32*light+.25*std::cos(54*a));
            else if (r<62) c=0x090808;
            else if (r<65) c=tint(0x55534d,1-.65*light);
            else if (r<77 && r>68 && fabs(a)<2.3 && std::cos(a*14)>.87) c=0xe0d9c9;
            else continue;
            dot(panel+i,cy+j,c);
        }
        float a=level[n]*.4488f;
        for (int i=20;i<47;++i)
            box(panel+int(i*std::sin(a))-2,cy-int(i*std::cos(a))-2,5,5,0x211f1d);
        label(panel,cy+84,title,2,0xe1daca);
    }
    Cabinet() {
        unsigned seed=42;
        for (int y=0;y<H;++y) for (int x=0;x<W;++x) {
            seed=1664525*seed+1013904223;
            float noise=int(seed>>24)/255.f-.5f;
            int edge=std::min({x,y,W-1-x,H-1-y});
            if (edge<28) {
                float grain=y+.7*std::sin(.009*x+.04*y)+1.2*std::sin(.004*x+.06*y);
                float value=.94+.13*std::sin(grain*1.7)+.1*std::sin(grain*.27)+.16*noise;
                if (edge<4 || edge>24) value*=y<5 || x<5 ? 1.6 : .45;
                dot(x,y,tint(0x79452b,value));
                continue;
            }
            if (edge<32) {dot(x,y,0x171311);continue;}
            float shine=1.04-.24*y/H+.025*std::sin(y*2.3)+.04*noise;
            Color c=tint(0xcfc6b3,shine);
            if (edge<36) c=y<36 || x<36 ? 0xf7f2de : 0x625c51;
            if (x>=44 && x<1276 && y>=44 && y<940) {
                float dx=(x-660)/576.f,dy=(y-492)/408.f;
                // The edges bow gently, leaving the entire text area flat.
                float u=std::abs(dx)*576+12*dy*dy-492;
                float v=std::abs(dy)*408+11*dx*dx-324;
                float d=std::hypot(std::max(u,0.f),std::max(v,0.f))+
                        std::min(std::max(u,v),0.f)-83;
                if (d<=0) {
                    float fade=std::max(0.f,1+d/21);
                    float shade=8*(dx*dx+dy*dy)+118*fade*fade;
                    if (y%3==2) shade+=23;
                    float gloss=15*std::max(0.f,-dy-.23f)*std::max(0.f,1-dx);
                    float alpha=shade+gloss;
                    dot(x,y,tint(0xd6e7ff,gloss/(alpha+.01f)),unsigned(alpha));
                    continue;
                }
                float light=.5f+.42f*dy+.14f*dx;
                c=tint(0x272626,shine,noise*5);
                if (d<6) c=0x09090a;
                else if (d<32) c=tint(0x474544,.32+light*(d-6)/23,noise*4);
                else if (d<35) c=tint(0x858076,1-light*.75);
                if (x<48 || x>=1272 || y<48 || y>=936) c=0x121110;
            }
            if (x>=1286 && x<1456 && y>=44 && y<940)
                c=tint(0x282826,shine,noise*5);
            dot(x,y,c);
        }
        label(panel,66,"COLOR",3,0xf0e8d4);
        Color stripe[]={0xdf5540,0xe78a37,0xf4c64e,0x63a982,0x5893be};
        for (int i=0;i<5;++i) box(panel-50+i*20,97,20,6,stripe[i]);
        dial(0,"BRIGHT");
        dial(1,"CONTRAST");
        for (int y=520;y<817;y+=11) {
            box(panel-72,y,144,8,0x0c0b0a);
            box(panel-72,y+7,144,1,0x595650);
        }
        box(panel-52,852,104,41,0x090908);
        box(panel-48,856,96,31,0x494744);
        box(panel-48,856,96,3,0x7d7972);
        box(panel-17,868,34,6,0xff5224);
        label(panel,905,"POWER",2,0xe1daca);
    }
};
static bool refresh(SDL_Texture *frame) {
    Cabinet cabinet;
    return SDL_UpdateTexture(frame,nullptr,cabinet.data.data(),W*4)==0;
}
}
