#pragma once

namespace deck {
// C64 switch numbers, in the same order as the KERNAL translation tables.
// The mechanical lock and RESTORE aren't separate matrix switches.
constexpr int lock=64, restore=65, H=434;
constexpr SDL_Rect dest{0,tv::H,tv::W,H};
constexpr SDL_Rect cabinet{0,0,tv::W,tv::H};
constexpr int fullHeight=tv::H+H;
struct Key {
    int id,x,y,w;
    const char *label;
    const char *upper;
};
static std::vector<Key> layout() {
    std::vector<Key> result;
    for (int row=0;row<5;++row) {
        int pitch=73+row*2, left=(tv::W-18*pitch)/2, y=67+row*65;
        int half=0;
        auto add=[&](int id,const char *label="",int units=2,const char *upper="") {
            result.push_back({id,left+half*pitch/2+2,y,units*pitch/2-4,label,upper});
            half+=units;
        };
        switch (row) {
        case 0:
            for (int id:{57,56,59,8,11,16,19,24,27,32,35,40,43,48}) add(id);
            add(51,"HOME",2,"CLR"); add(0,"DEL",2,"INST");
            break;
        case 1:
            add(58,"CTRL",3);
            for (int id:{62,9,14,17,22,25,30,33,38,41,46,49,54}) add(id);
            add(restore,"RESTORE",3);
            break;
        case 2:
            add(63,"STOP",2,"RUN"); add(lock,"LOCK",2,"SHIFT");
            for (int id:{10,13,18,21,26,29,34,37,42,45,50,53}) add(id);
            add(1,"RETURN",4);
            break;
        case 3:
            add(61,"C="); add(15,"SHIFT",3);
            for (int id:{12,23,20,31,28,39,36,47,44,55}) add(id);
            add(52,"SHIFT",3); add(7,"CRSR",2,"^"); add(2,"CRSR",2,"_");
            break;
        case 4: half=7; add(60," ",18); break;
        }
        if (row<4) {
            half=33;
            const char *odd[]={"F1","F3","F5","F7"},*even[]={"F2","F4","F6","F8"};
            add(row==3 ? 3 : 4+row,odd[row],3,even[row]);
        }
    }
    return result;
}
static const auto caps=layout();
static uint8_t code(int id,int mod) {
    int table=mod==58 ? 0xc78 : mod==61 ? 0xc03 : mod==15 || mod==52 ? 0xbc2 : 0xb81;
    return kernalRom[table+id];
}
static bool graphic(int c) { return c>0xa0 && c<=0xdf; }
static bool function(int id) { return id>=3 && id<=6; }
static bool modifier(int id) { return id==15 || id==52 || id==58 || id==61; }
static int pressed=-1,hover=-1,legend=-1,latch=-1,combo=-1;
static bool locked=false;
static void cancel() {
    pressed=hover=legend=latch=combo=-1;
    locked=false;
}
static void sync() {
    pointerKeys.fill(false);
    if (directKeyboard || joystickMode) {
        if (locked) pointerKeys[15]=true;
        if (latch>=0) pointerKeys[latch]=true;
        if (combo>=0) pointerKeys[combo]=true;
        if (pressed>=0 && pressed<64 && !modifier(pressed)) pointerKeys[pressed]=true;
    }
    rebuildMatrix();
}
static const Key *hit(int x,int y) {
    for (auto& k:caps)
        if (x>=k.x && x<k.x+k.w && y>=k.y && y<k.y+62) return &k;
    return nullptr;
}
static void release() {
    if (pressed<0) return;
    if (!modifier(pressed) && pressed!=lock) latch=-1;
    pressed=combo=-1;
    sync();
}
// Split the front legends into Commodore (left) and Shift (right).
// Keep the central part of the cap available for the unmodified key.
static int legendAt(const Key& k,int x,int y) {
    int id=k.id;
    if (id>=64 || modifier(id)) return -1;
    int plain=code(id,-1),shifted=code(id,15);
    if (y-k.y>=40) {
        if (plain>='0' && plain<='9') return 58;
        if (function(id)) return 15;
        int side=x-k.x<k.w/2 ? 61 : 15;
        if (graphic(code(id,side))) return side;
    } else if (k.upper[0] && !function(id) && y-k.y<20) return 15;
    else if (!k.label[0] && x-k.x>k.w/2+3 && shifted<128 && shifted!=plain) return 15;
    return -1;
}
static void motion(int x,int y) {
    auto k=hit(x,y);
    hover=k ? k->id : -1;
    legend=k ? legendAt(*k,x,y) : -1;
}
static void click(int x,int y) {
    release();
    auto k=hit(x,y);
    if (!k) return;
    int id=pressed=k->id;
    if (id==restore) {
        cpu.nmiPending=true;
        waiting=false;
        return;
    }
    if (id==lock) locked=!locked;
    else if (modifier(id)) latch=latch==id ? -1 : id;
    else {
        auto mods=SDL_GetModState();
        combo=latch;
        if (combo<0) {
            if (mods&KMOD_CTRL) combo=58;
            else if (mods&KMOD_ALT) combo=61;
            else if (locked || (mods&KMOD_SHIFT)) combo=15;
            else combo=legendAt(*k,x,y);
        }
        if (!directKeyboard && !joystickMode) {
            auto c=code(id,combo);
            if (id==63 && combo<0) interrupt=1;
            else if (c!=255) keys.push_back(c);
        }
    }
    sync();
}

// The key tops recede with each row. Draw the sloping shoulders, front
// legends and case into a cached texture at the TV's logical resolution.
using Color=tv::Color;
struct Surface {
    std::vector<Color> pixels=std::vector<Color>(tv::W*H);
    void box(int x,int y,int w,int h,Color c) {
        for (int j=y;j<y+h;++j) std::fill_n(pixels.data()+j*tv::W+x,w,c);
    }
    void text(int x,int y,const char *s,int n,Color c) {
        x-=(int(strlen(s))*6-1)*n/2;
        for (;*s;++s,x+=6*n)
            for (int i=0;i<5;++i) for (int j=0;j<7;++j)
                if (tv::glyph[*s-32][i]&(1<<j)) box(x+i*n,y+j*n,n,n,c);
    }
    void symbol(int x,int y,int ch,int n,Color c) {
        int sc=ch>=192 ? ch-128 : ch>=160 ? ch-64 : ch&63;
        for (int i=0;i<8;++i) for (int j=0;j<8;++j)
            if (characterROM[sc*8+j]&(128>>i)) box(x+(i-4)*n,y+j*n,n,n,c);
    }
    void key(const Key& k) {
        int id=k.id,x=k.x,w=k.w,cx=x+w/2;
        bool down=id==pressed || id==latch || (id==lock && locked) || id==combo;
        int y=k.y+(down ? 4 : 0);
        Color base=function(id) ? 0xaf6538 : 0x4d4039;
        if (down) base=0x98642a;
        else if (id==hover) base=tv::tint(base,1.22,20);
        constexpr Color ink=0xfff6df;
        auto mark=[&](int mod) -> Color {
            return id==hover && legend==mod ? 0xffda58 : ink;
        };
        for (int j=0;j<62;++j) {
            int inset=j<3 ? 8-j*2 : j<38 ? 4 : j<44 ? 3-(j-38)/2 : j>=59 ? j-58 : 0;
            float light=j<2 ? 1.7f : j<38 ? .90f+.27f*j/38 : j<40 ? 1.42f : j<60 ? .71f : .49f;
            box(x+inset,y+j,w-2*inset,1,tv::tint(base,light));
            if (j>2 && j<59) {
                box(x+inset,y+j,3,1,tv::tint(base,1.37f));
                box(x+w-inset-3,y+j,3,1,tv::tint(base,.54f));
            }
        }
        if (function(id)) {
            text(cx,y+10,k.label,3,mark(-1));
            text(cx,y+44,k.upper,2,mark(15));
        } else if (id==7 || id==2) {
            symbol(cx,y+2,id==7 ? 94 : 95,2,mark(15));
            text(cx,y+21,"CRSR",2,ink);
            for (int j=0;j<6;++j) {
                if (id==7) box(cx-6+j,y+48+j,13-2*j,1,ink);
                else box(cx+j,y+45+j,1,13-2*j,ink);
            }
        } else if (*k.label) {
            if (*k.upper) text(cx,y+4,k.upper,2,mark(15));
            text(cx,y+(*k.upper ? 21 : 13),k.label,id==61 ? 3 : 2,mark(-1));
        } else {
            int plain=code(id,-1),shift=code(id,15),cbm=code(id,61);
            bool pair=shift<128 && shift!=plain;
            symbol(cx-(pair ? 14 : 0),y+8,plain,3,mark(-1));
            if (pair) symbol(cx+14,y+8,shift,3,mark(15));
            if (graphic(cbm) && cbm!=shift) symbol(cx-15,y+43,cbm,2,mark(61));
            if (graphic(shift)) symbol(cx+(cbm==shift ? 0 : 15),y+43,shift,2,mark(15));
            if (plain>='1' && plain<='8') {
                const char *colors[]={"BLK","WHT","RED","CYN","PUR","GRN","BLU","YEL"};
                text(cx,y+44,colors[plain-'1'],2,mark(58));
            }
            if (plain=='9' || plain=='0') text(cx,y+44,plain=='9' ? "RVS" : "OFF",2,mark(58));
        }
    }
    Surface() {
        for (int y=0;y<H;++y) {
            int edge=std::max(3,49-y/8)+std::max(0,y-420)/2;
            box(0,y,tv::W,1,0x191512);
            float light=y<6 ? .62f : y<10 ? 1.16f : y<405 ? 1.f-.10f*y/405 : y<409 ? 1.1f : y<414 ? .48f : .67f;
            box(edge,y,tv::W-2*edge,1,tv::tint(0xc4b69e,light));
            if (y>=57 && y<396) {
                int row=y-57;
                int rim=85-row*16/65;
                int gap=116+row*3/65;
                // Separate cutouts for the main bank, function keys and space bar.
                Color shade=y<63 ? 0x685b4c : 0x211b18;
                if (y<329) {
                    box(rim,y,tv::W-2*rim-gap-30,1,shade);
                    box(tv::W-rim-gap-16,y,gap+16,1,shade);
                }
                if (y>=323) box(296,y,748,1,shade);
            }
        }
        box(86,19,345,30,0x382f28);
        text(195,27,"COMMODORE",2,0xf3ebe1);
        Color stripes[]={0xd6472d,0xf59b25,0xffdb48,0x73bb68,0x5cb2ca};
        for (int i=0;i<5;++i) box(300+i*13,23,12,22,stripes[i]);
        text(398,24,"64",3,0xf3ebe1);
        for (int i=0;i<72;++i) {
            box(466+i*11,19,5,27,0x776955);
            box(471+i*11,19,2,27,0xe4d8c3);
        }
        text(1330,26,"POWER",2,0x413830);
        box(1383,22,22,22,0x5d3126);
        box(1386,25,16,16,0xfe341a);
        box(1388,27,7,5,0xffad7c);
        for (auto& k:caps) key(k);
    }
};
static SDL_Texture *texture;
static std::array<int,6> previous{-2};
static std::array<int,6> state() {
    return {hover,legend,pressed,latch,combo,locked};
}
static int draw(SDL_Renderer *r) {
    if (state()!=previous) {
        Surface image;
        if (SDL_UpdateTexture(texture,nullptr,image.pixels.data(),tv::W*4)) return -1;
        previous=state();
    }
    return SDL_RenderCopy(r,texture,nullptr,&dest);
}
}
