#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <filesystem>
#include <string>
#include <vector>

// CBM DOS disk. Addresses are track/sector pairs, not offsets
// supplied by the guest. Validate the complete chain before touching RAM.
class D64 {
    using Bytes=std::vector<uint8_t>;
    struct Entry {
        uint8_t type,track,sector;
        std::string name;
        unsigned blocks;
    };
    Bytes image;
    std::vector<Entry> entries;
    std::array<unsigned,44> start{};
    unsigned tracks=0;
    bool intact=false; // the directory chain ends normally on track 18

    const uint8_t *block(unsigned t,unsigned s) const {
        if (!t || t>tracks || s>=start[t+1]-start[t]) return nullptr;
        return image.data()+256*(start[t]+s);
    }
    static std::string name(const uint8_t *p,unsigned size) {
        while (size && p[size-1]==0xa0) --size;
        std::string text;
        for (unsigned i=0;i<size;++i) {
            uint8_t c=p[i];
            if (c>=0xc1 && c<=0xda) c-=128;
            text+=c>=32 && c<127 ? char(c) : ' ';
        }
        return text;
    }
    static char upper(char c) { return c>='a' && c<='z' ? c-32 : c; }
    static bool matches(const std::string& pattern,const std::string& text) {
        for (size_t i=0;i<pattern.size();++i) {
            if (pattern[i]=='*') return true;
            if (i>=text.size() || (pattern[i]!='?' && upper(pattern[i])!=upper(text[i]))) return false;
        }
        return pattern.size()==text.size();
    }
    Bytes directory(const std::string& pattern) const {
        Bytes result={1,8};
        auto line=[&](unsigned number,const std::string& text) {
            unsigned next=0x0801+result.size()-2+5+text.size();
            for (unsigned n:{next,number}) {
                result.push_back(n&255);
                result.push_back(n>>8);
            }
            result.insert(result.end(),text.begin(),text.end());
            result.push_back(0);
        };
        const auto bam=block(18,0);
        auto title=name(bam+144,16);
        title.resize(16,' ');
        line(0,"\x12\""+title+"\" "+name(bam+162,5));
        static const char *types[]={"DEL","SEQ","PRG","USR","REL","???","???","???"};
        for (const auto& e:entries) {
            if (!matches(pattern,e.name)) continue;
            std::string label="\""+e.name+"\"";
            label.resize(18,' ');
            line(e.blocks,label+((e.type&128)?" ":"*")+types[e.type&7]+((e.type&64)?"<":""));
        }
        unsigned free=0;
        for (unsigned t=1;t<=35;++t) if (t!=18) free+=bam[4*t];
        line(free,"BLOCKS FREE.");
        result.insert(result.end(),{0,0});
        return result;
    }
    // Stage all changes on a private copy. Reject inconsistent chains
    // rather than allocating a sector referenced by another directory entry.
    int put(std::string filename,const Bytes& data,unsigned type,bool scratch) {
        if (tracks!=35 || !intact || data.size()>664*254) return 5;
        bool replace=!scratch && !filename.empty() && filename[0]=='@';
        if (replace) filename.erase(0,1);
        if (!scratch && filename.substr(0,2)=="0:") filename.erase(0,2);
        else if (!scratch && filename.substr(0,1)==":") filename.erase(0,1);
        if (filename.empty() || filename.size()>16 ||
            filename.find_first_of(":*?,")!=std::string::npos) return 8;
        auto sector=[&](unsigned t,unsigned s){ return image.data()+256*(start[t]+s); };
        auto bam=sector(18,0);
        auto freeBit=[&](unsigned t,unsigned s)->uint8_t& { return bam[4*t+1+s/8]; };
        auto available=[&](unsigned t,unsigned s){ return freeBit(t,s)&(1<<(s%8)); };
        auto mark=[&](unsigned t,unsigned s,bool free) {
            freeBit(t,s)^=1<<(s%8);
            bam[4*t]+=free ? 1 : -1;
            if (image.size()==683*257) image[683*256+start[t]+s]=1;
        };
        if (bam[0]!=18 || bam[1]!=1 || available(18,0)) return 5;
        for (unsigned t=1;t<=35;++t) {
            unsigned n=0;
            for (unsigned s=0;s<start[t+1]-start[t];++s) n+=!!available(t,s);
            if (n!=bam[4*t]) return 5;
        }
        using Address=std::pair<unsigned,unsigned>;
        std::vector<Address> old;
        std::array<bool,683> used{};
        uint8_t *slot=nullptr,*existing=nullptr,*last=nullptr;
        for (unsigned d=1;d;d=last[0] ? last[1] : 0) {
            if (available(18,d)) return 5;
            last=sector(18,d);
            for (unsigned i=2;i<256;i+=32) {
                auto e=last+i;
                if (!e[0]) { if (!slot) slot=e; continue; }
                if ((e[0]&7)>3 || !(e[0]&128)) return 5;
                bool same=matches(filename,name(e+3,16));
                if (same) {
                    if ((!replace && !scratch) || existing || (e[0]&64) || (!scratch && (e[0]&7)!=type)) return 2;
                    existing=e;
                }
                unsigned t=e[1],s=e[2];
                while (t) {
                    auto p=block(t,s);
                    if (!p || t==18 || available(t,s) || used[start[t]+s]) return 5;
                    used[start[t]+s]=true;
                    if (same) old.emplace_back(t,s);
                    t=p[0]; s=p[1];
                }
            }
        }
        if (scratch) {
            if (!existing) return 4;
            for (auto [t,s]:old) mark(t,s,true);
            existing[0]=0;
            return 0;
        }
        if (existing) slot=existing;
        if (!slot) {
            unsigned d=1;
            while (d<19 && !available(18,d)) ++d;
            if (d==19) return 5;
            mark(18,d,false);
            last[0]=18; last[1]=d;
            auto p=sector(18,d);
            std::fill_n(p,256,0);
            p[1]=255;
            slot=p+2;
        }
        for (auto [t,s]:old) mark(t,s,true);
        std::fill_n(slot,30,0);
        slot[0]=128|type;
        std::fill_n(slot+3,16,0xa0);
        std::transform(filename.begin(),filename.end(),slot+3,upper);
        unsigned blocks=std::max(1u,unsigned(data.size()+253)/254);
        slot[28]=blocks&255;
        slot[29]=blocks>>8;
        auto link=slot+1;
        size_t offset=0;
        for (unsigned t=1;t<=35;++t) if (t!=18) {
            for (unsigned s=0;s<start[t+1]-start[t];++s) {
                if (!available(t,s)) continue;
                mark(t,s,false);
                link[0]=t; link[1]=s;
                link=sector(t,s);
                std::fill_n(link,256,0);
                size_t n=std::min<size_t>(254,data.size()-offset);
                std::copy_n(data.begin()+offset,n,link+2);
                offset+=n;
                if (offset==data.size()) { link[1]=n+1; return 0; }
            }
        }
        return 5;
    }
    std::filesystem::path saves;
    bool hasSave=false;
public:
    bool mountFile(std::ifstream& input,const std::string& path) {
        namespace fs=std::filesystem;
        if (!mount(input)) return false;
        fs::path target(path);
        if (target.stem().extension()!=".saves") target.replace_extension(".saves.d64");
        std::error_code ec;
        bool found=fs::exists(target,ec);
        if (ec) return false;
        if (found) {
            std::ifstream saved(target,std::ios::binary);
            if (!mount(saved)) return false;
        }
        saves=target;
        hasSave=found;
        return true;
    }
    int save(const std::string& filename,const Bytes& bytes,unsigned type=2) {
        return update(filename,bytes,type,false);
    }
    int scratch(const std::string& filename) {
        if (filename.empty() || filename[0]=='@') return 8;
        return update(filename,{},0,true);
    }
    int publishFormat(const Bytes& data) {
        if (saves.empty() || !standard() || data.size()!=683*256) return 5;
        // Require a fresh BAM and an empty directory. A format clears
        // any recorded sector errors but preserves the image geometry.
        auto bam=data.data()+357*256;
        for (unsigned t=1;t<=35;++t) {
            unsigned count=start[t+1]-start[t],used=t==18 ? 2 : 0;
            auto row=bam+4*t;
            unsigned bits=row[1]+256u*row[2]+65536u*row[3];
            if (row[0]!=count-used || bits!=(1u<<count)-(1u<<used)) return 5;
        }
        for (unsigned i=2;i<256;i+=32) if (bam[256+i]) return 5;
        D64 copy=*this;
        copy.image=data;
        copy.image.resize(image.size(),1);
        return publish(copy);
    }
    int writeSector(unsigned t,unsigned s,const uint8_t *data) {
        if (saves.empty() || !standard() || !block(t,s)) return 5;
        D64 copy=*this;
        size_t index=start[t]+s;
        std::copy_n(data,256,copy.image.begin()+256*index);
        if (copy.image.size()==683*257) copy.image[683*256+index]=1;
        return publish(copy);
    }
private:
    int update(const std::string& filename,const Bytes& bytes,unsigned type,bool scratch) {
        if (saves.empty()) return 5;
        D64 copy=*this;
        int status=copy.put(filename,bytes,type,scratch);
        if (status) return status;
        return publish(copy);
    }
    int publish(const D64& copy) {
        namespace fs=std::filesystem;
        // Serialize writers and reject stale sessions. Publish only a
        // fully written image whose directory can be mounted again.
        auto lock=saves;
        lock+=".tmp";
        std::error_code ec;
        if (!fs::create_directory(lock,ec)) return 5;
        struct Cleanup {
            fs::path dir;
            ~Cleanup() {
                std::error_code ec;
                fs::remove(dir/"image",ec);
                fs::remove(dir,ec);
            }
        } cleanup{lock};
        if (fs::exists(saves,ec)!=hasSave || ec) return 5;
        if (hasSave) {
            std::ifstream previous(saves,std::ios::binary);
            D64 current;
            if (!current.mount(previous) || current.image!=image) return 5;
        }
        auto temp=lock/"image";
        std::ofstream out(temp,std::ios::binary);
        out.write(reinterpret_cast<const char*>(copy.image.data()),copy.image.size());
        out.close();
        if (!out) return 5;
        std::ifstream check(temp,std::ios::binary);
        D64 updated;
        if (!updated.mount(check) || updated.image!=copy.image) return 5;
        check.close();
        fs::rename(temp,saves,ec);
        if (ec) return 5;
        image.swap(updated.image);
        entries.swap(updated.entries);
        intact=updated.intact;
        hasSave=true;
        return 0;
    }
public:
    unsigned sectorError(unsigned t,unsigned s) const {
        if (!block(t,s)) return 1;
        size_t count=start[tracks+1];
        return image.size()==257*count ? image[256*count+start[t]+s] : 1;
    }
    unsigned trackCount() const { return tracks; }
    bool standard() const { return tracks==35; }
    const uint8_t *rawImage() const { return image.data(); }
    bool mounted() const { return tracks!=0; }
    bool mount(std::ifstream& input) {
        *this=D64{};
        for (unsigned t=1;t<=42;++t)
            start[t+1]=start[t]+(t<=17 ? 21 : t<=24 ? 19 : t<=30 ? 18 : 17);
        image.resize(257*start[43]+1);
        input.read(reinterpret_cast<char*>(image.data()),image.size());
        if (input.bad()) return false;
        image.resize(input.gcount());
        for (unsigned t:{35,40,42})
            if (image.size()==256*start[t+1] || image.size()==257*start[t+1]) tracks=t;
        if (!tracks) return false;
        // Directory sectors occupy track 18, starting at 18/1. Data sides
        // and protected disks often have a looping or foreign directory.
        // List what precedes the damage. Only host saves need a valid chain.
        bool seen[19]{};
        unsigned t=18,s=1;
        while (t) {
            if (t!=18 || !s || s>=19 || seen[s]) return true;
            seen[s]=true;
            auto p=block(t,s);
            for (unsigned i=2;i<256;i+=32) {
                auto e=p+i;
                if (e[0]) entries.push_back({e[0],e[1],e[2],name(e+3,16),e[28]+256u*e[29]});
            }
            t=p[0]; s=p[1];
        }
        intact=true;
        return true;
    }
    // KERNAL error number, zero on success.
    int load(std::string pattern,Bytes& result,unsigned type=2) const {
        if (!mounted()) return 5;
        if (pattern.empty()) return 8;
        if (pattern[0]=='@') pattern.erase(0,1);
        if (pattern.empty()) return 8;
        bool listing=pattern[0]=='$';
        if (listing) pattern.erase(0,1);
        if (pattern.substr(0,2)=="0:") pattern.erase(0,2);
        else if (pattern.substr(0,1)==":") pattern.erase(0,1);
        if (listing) {
            if (pattern.empty() || pattern=="0") pattern="*";
            result=directory(pattern);
            return 0;
        }
        for (const auto& e:entries) {
            unsigned kind=e.type&7;
            if (!(e.type&128) || (kind!=1 && kind!=2) || (type && kind!=type) ||
                !matches(pattern,e.name)) continue;
            unsigned t=e.track,s=e.sector;
            std::vector<bool> seen(start[tracks+1]);
            result.clear();
            while (t) {
                auto p=block(t,s);
                if (!p || seen[start[t]+s]) return 4;
                seen[start[t]+s]=true;
                if (!p[0] && !p[1]) return 4;
                unsigned end=p[0] ? 256 : p[1]+1;
                result.insert(result.end(),p+2,p+end);
                t=p[0]; s=p[1];
            }
            return !type || kind==1 || result.size()>=2 ? 0 : 4;
        }
        return 4;
    }
};
