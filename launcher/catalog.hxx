#pragma once
#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

namespace library {
namespace fs=std::filesystem;
struct Profile {
    const char *stem,*title,*input="auto",*hint="";
};
constexpr Profile known[]={
    {"ballnchain","Ball and Chain","joy"},
    {"beltrunner","Beltrunner","joy"},
    {"bricks","Brick's Revenge","joy"},
    {"corescape","Corescape","joy"},
    {"goftancient","Gates of the Ancient","joy"},
    {"metalmayhem","Metal Mayhem","joy"},
    {"minotrace","Minotrace","joy"},
    {"overload","Overload","joy"},
    {"plekthora","Plekthora","joy"},
    {"portalbuster","Portal Buster","joy"},
    {"shalldom","Shallow Domains","joy"},
    {"gladsheim-nomusic","Gladsheim - No Music","matrix","N NEW   V SAVE   L LOAD"},
    {"konia","The Konia Project","joy"},
    {"pogobot1.2","Pogo Bot 1.2","joy"},
    {"snake64","Snake","text","Z AND / TURN   RETURN PAUSES"},
    {"rocketlnd","Rocket Lander","joy","TWO PLAYERS   W AND UP TO LAUNCH"},
    {"t2048","2048 - Zwei hoch 11","text","F1 START   WASD MOVE   U UNDO"},
    {"scroll","Scrolling Shooter","joy","IJKL MOVE   SPACE START / FIRE"},
    {"bitmap","Bitmap Shooter","joy","SPACE START   IJKL MOVE"},
    {"space-shooter","Space Shooter","joy","F START   WASD MOVE"},
    {"space-shooter-15","Space Shooter - 15","joy","F START   WASD MOVE"},
    {"queensfootsteps","The Queen's Footsteps","text","SPACE ADVANCES   TYPE COMMANDS"},
    {"mm","MultiMan","joy","ARROWS MOVE AND JUMP"},
    {"pong","Ping Pong","joy","F SERVE   W / S MOVE"},
    {"wolf","C64Wolf","joy","WASD MOVE"},
    {"rays-pills","Ray's Pills","joy","SPACE START / FIRE"},
    {"hangman-xl-packed","Hangman XL","matrix","TYPE LETTERS"},
    {"defuse64","Defuse 64","joy","F START   RETURN SELECT"},
    {"ghosthour","Ghost Hour","joy","F START   A / D WALK   W JUMP"},
    {"dreadcastle-1.2","Dreadcastle","joy"},
    {"cryptmorrow-1.0.1","Cryptmorrow","joy"},
    {"parking","Parking Ticket","joy"},
    {"laserinvaders","Laser Invaders","joy"},
    {"hammurabi","Hammurabi","text","TYPE NUMBERS AND PRESS RETURN"},
    {"tinybubbles","Tiny Bubbles","joy","A / D AIM   F SHOOT"},
    {"hearts","Hearts and Bones","matrix","SPACE CONTINUE   F1 START"},
    {"c64maze","C64maze","auto","P MAP   T F G V MOVE"},
    {"c64circuits","C64 Circuits","text","R REVEAL   X BLOCK   RETURN CHECK"},
    {"tenlander","Tenlander","joy","W THRUST"},
    {"balloonflight","Balloon Flight","joy"},
    {"blackjack","Black Jack","text","G START"},
    {"briscola","Briscola","text","P START"},
    {"unigames","The Uni Games","joy","SPACE CONTINUE   F SELECT"},
    {"motron","Motron","text","ENTER NAMES THEN F9 AND SPACE"},
    {"ronino","Ronino","joy","ARROWS AND SPACE"},
    {"gladsheim","Gladsheim","matrix","N NEW   V SAVE   L LOAD"},
    {"raid","Raid on Fort Knox Deluxe","joy"},
    {"panik_boom","Panik Boom","joy"},
    {"snek64","Snek64","joy"},
    {"crowboy","Crow Boy","joy"},
    {"nature","Back to Nature","text"},
    {"rex","C-Rex Offline","joy"},
    {"mineshaftgap","Mineshaft Gap","joy"},
    {"termwalker","Terminal Walker","joy","F AT TITLE AND AGAIN AFTER STORY"},
    {"soilediron","Soiled Iron","joy"},
    {"brokenaltars","Broken Altars","joy"},
    {"roguebot","Roguebot","joy"},
    {"comchinko","Comchinko","joy"},
    {"trenchangle","Trenchangle","matrix","F1 START   THEN F12 FOR JOYSTICK"},
    {"bcjoywadx","Broken Crown","matrix","SPACE THEN F12 FOR JOYSTICK"},
    {"lightcycle","Light Cycle Duel Deluxe","matrix","SPACE THEN F12 FOR JOYSTICK"},
    {"kosmodrom","Kosmodrom","matrix","WAIT FOR INTRO   SPACE THEN F12"},
    {"death_weapon","Death Weapon","joy"},
    {"stercore_xd","Stercore XD","joy"},
    {"sfirehawk64","Space Firehawk","joy"}
};

struct Game {
    fs::path path;
    std::string title,format,entry,input="auto",hint;
    bool drive=false;
};

inline std::string lower(std::string name) {
    for (char& c:name) if (c>='A' && c<='Z') c+='a'-'A';
    return name;
}

inline void add(std::vector<Game>& list,const fs::path& path,bool bundled) {
    auto ext=lower(path.extension().string());
    auto name=lower(path.stem().u8string());
    if (ext!=".prg" && ext!=".d64" && ext!=".g64" && ext!=".crt" && ext!=".bas") return;
    if (name.size()>=6 && name.substr(name.size()-6)==".saves") return;
    if (bundled) {
        // Keep the generated raster fixtures out of the default game shelf.
        for (auto demo:{"borders","crunch","ecm","fli","lightpen","raster","vsp","dead_test","gen",
                        "caruso-many","caruso-sine","caruso-split","cubism-logo","cubism-sine"})
            if (name==demo) return;
        if (name.size()==5 && name.substr(0,3)=="mux" && name[3]>='4' &&
            name[3]<='7' && (name[4]=='0'||name[4]=='1')) return;
    }
    Game g;
    g.path=path;
    g.title=path.stem().u8string();
    std::replace(g.title.begin(),g.title.end(),'_',' ');
    g.format=ext.substr(1);
    if (ext==".g64") g.drive=true;
    if (ext==".d64") {
        g.entry=name=="laserinvaders" ? "LASERINVADERS" : "*";
        // Disk loaders which talk to the drive need the 1541 CPU.
        // Prefer it for unknown disks. These titles use the tested host path.
        g.drive=true;
        for (auto host:{"laserinvaders","tinybubbles","hearts","gladsheim","gladsheim-nomusic",
                        "queensfootsteps","games"}) if (name==host) g.drive=false;
        if (bundled && name=="games") {
            // The compilation produced by games/build-disk.sh.
            for (auto entry:{"scroll","snake","2048","shooter","shooter15","rocket","bitmap"}) {
                g.entry=entry;
                g.title=std::string("Games Disk / ")+entry;
                g.input=(g.entry=="2048" || g.entry=="snake") ? "text" : "joy";
                list.push_back(g);
            }
            return;
        }
    }
    for (const auto& p:known) if (name==p.stem) {
        g.title=p.title;
        g.input=p.input;
        g.hint=p.hint;
        break;
    }
    if (g.input=="joy" && g.hint.empty()) g.hint="F FIRE   WASD MOVE   F9 CHANGE INPUT";
    list.push_back(g);
}

inline std::vector<Game> scan(const fs::path& folder,bool bundled) {
    std::vector<Game> list;
    auto read=[&](const fs::path& dir) {
        std::error_code err;
        fs::directory_iterator it(dir,err),end;
        while (!err && it!=end) {
            if (it->is_regular_file(err)) add(list,it->path(),bundled);
            it.increment(err);
        }
    };
    read(folder);
    read(folder/"extras");
    std::sort(list.begin(),list.end(),[](const Game& a,const Game& b) {
        auto x=lower(a.title),y=lower(b.title);
        return x==y ? a.path<b.path : x<y;
    });
    return list;
}
}
