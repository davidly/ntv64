#pragma once

// Approximate a PAL receiver after demodulation.
static void palDisplay() {
    using Line=std::array<uint32_t,width+4>;
    Line luma,chroma;
    std::array<uint32_t,width> previous{};
    for (int y=0;y<height;) {
        auto row=pixels.data()+y*width;
        // The first line in a run can inherit different chroma. From
        // the second line on, both filter inputs are identical.
        int end=y+1;
        while (end<height && !std::memcmp(row,pixels.data()+end*width,width*sizeof(*row))) ++end;
        for (int x=0;x<width;++x) {
            int c=row[x],r=(c>>16)&255,g=(c>>8)&255,b=c&255;
            int l=(77*r+150*g+29*b+128)>>8;
            luma[x+2]=l;
            // Bias both differences by 256 and filter them together.
            // Even after summing two rows, 32*511 fits in each half.
            chroma[x+2]=(c&0xff00ff)+(256-l)*0x10001;
        }
        for (auto line:{&luma,&chroma}) {
            (*line)[0]=(*line)[1]=(*line)[2];
            (*line)[width+3]=(*line)[width+2]=(*line)[width+1];
        }
        int last=std::min(end,y+2);
        for (;y<last;++y,row+=width) {
            for (int x=0;x<width;++x) {
                int l=(luma[x+1]+6*luma[x+2]+luma[x+3]+4)/8;
                auto sum=chroma[x]+4*chroma[x+1]+6*chroma[x+2]+4*chroma[x+3]+chroma[x+4];
                auto both=sum+(y ? previous[x] : sum);
                previous[x]=sum;
                int dr=(int(both>>16)-8192)/32;
                int db=(int(both&65535)-8192)/32;
                int dg=-(77*dr+29*db)/150;
                auto pack=[&](int diff){return std::clamp(l+diff,0,255);};
                row[x]=(pack(dr)<<16)|(pack(dg)<<8)|pack(db);
            }
        }
        for (;y<end;++y,row+=width) std::copy_n(row-width,width,row);
    }
}
