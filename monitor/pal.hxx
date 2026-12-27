#pragma once

// Approximate a PAL receiver after demodulation. Luma has a wider
// passband than chroma. Average color differences with a one-line delay.
static void palDisplay() {
    struct Sample { int y,r,b; };
    std::array<Sample,width+4> line{};
    std::array<Sample,width> delay{};
    for (int y=0;y<height;++y) {
        auto row=pixels.data()+y*width;
        for (int x=0;x<width;++x) {
            int c=row[x],r=(c>>16)&255,g=(c>>8)&255,b=c&255;
            int l=(77*r+150*g+29*b+128)>>8;
            line[x+2]={l,r-l,b-l};
        }
        line[0]=line[1]=line[2];
        line[width+3]=line[width+2]=line[width+1];
        for (int x=0;x<width;++x) {
            auto p=line.data()+x;
            int l=(p[1].y+6*p[2].y+p[3].y+4)/8;
            auto chroma=[&](int Sample::*channel) {
                return p[0].*channel+4*(p[1].*channel)+6*(p[2].*channel)+
                       4*(p[3].*channel)+p[4].*channel;
            };
            int r=chroma(&Sample::r),b=chroma(&Sample::b);
            int dr=(r+(y ? delay[x].r : r))/32;
            int db=(b+(y ? delay[x].b : b))/32;
            delay[x]={0,r,b};
            int dg=-(77*dr+29*db)/150;
            auto pack=[&](int diff){return std::clamp(l+diff,0,255);};
            row[x]=(pack(dr)<<16)|(pack(dg)<<8)|pack(db);
        }
    }
}
