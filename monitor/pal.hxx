#pragma once

// Approximate a PAL receiver after demodulation. Keep the channels in
// separate rows so the compiler can vectorize adjacent output pixels.
static void palDisplay() {
    using Line=std::array<int,width+4>;
    Line luma,red,blue;
    std::array<int,width> prevRed{},prevBlue{};
    for (int y=0;y<height;++y) {
        auto row=pixels.data()+y*width;
        for (int x=0;x<width;++x) {
            int c=row[x],r=(c>>16)&255,g=(c>>8)&255,b=c&255;
            int l=(77*r+150*g+29*b+128)>>8;
            luma[x+2]=l;
            red[x+2]=r-l;
            blue[x+2]=b-l;
        }
        for (auto line:{&luma,&red,&blue}) {
            (*line)[0]=(*line)[1]=(*line)[2];
            (*line)[width+3]=(*line)[width+2]=(*line)[width+1];
        }
        for (int x=0;x<width;++x) {
            int l=(luma[x+1]+6*luma[x+2]+luma[x+3]+4)/8;
            // Chroma has a narrower bandwidth and a one-line delay.
            auto chroma=[&](const Line& p) {
                return p[x]+4*p[x+1]+6*p[x+2]+4*p[x+3]+p[x+4];
            };
            int r=chroma(red),b=chroma(blue);
            int dr=(r+(y ? prevRed[x] : r))/32;
            int db=(b+(y ? prevBlue[x] : b))/32;
            prevRed[x]=r;
            prevBlue[x]=b;
            int dg=-(77*dr+29*db)/150;
            auto pack=[&](int diff){return std::clamp(l+diff,0,255);};
            row[x]=(pack(dr)<<16)|(pack(dg)<<8)|pack(db);
        }
    }
}
