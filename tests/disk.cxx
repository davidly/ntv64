#include <cassert>
#include <iterator>
#include "d64.hxx"
#include "drive.hxx"
#include "roms.hxx"

uint8_t memory[65536];

static void checkDrive(const D64& disk) {
    drive::mount(disk.rawImage(),dos1541Rom);
    assert(drive::processor.pc==(dos1541Rom[0x3ffc]|dos1541Rom[0x3ffd]<<8));
    drive::write(0x02e2,0x59);
    drive::write(0xa2e2,1); // Krill writes here during transmission.
    assert(drive::read(0x02e2)==0x59 && drive::read(0xa2e2)==dos1541Rom[0x22e2]);

    drive::setHost(0);
    drive::write(0x1802,0x1a);
    drive::write(0x180c,1);
    drive::write(0x180e,0x82);
    drive::setHost(8);
    assert(drive::serial.irq() && (drive::read(0x1800)&0x81)==0x81);
    drive::read(0x1801);
    assert(!drive::serial.irq());
    drive::write(0x1800,16);
    assert(drive::lines()==128); // ATNA releases DATA while ATN is still low.
    drive::write(0x1800,24);
    assert(drive::lines()==132);
    drive::write(0x180e,0xc0);
    drive::write(0x1804,10);
    drive::write(0x1805,0);
    drive::advance(8);
    assert(!drive::serial.irq());
    drive::advance(4);
    assert(drive::serial.irq());
    drive::read(0x1804);
    assert(!drive::serial.irq());

    assert(drive::tracks[1].size()==7692 && drive::tracks[18].size()==7142);
    assert(drive::tracks[25].size()==6666 && drive::tracks[35].size()==6250);
    drive::Via via{};
    via.write(11,128);
    via.write(4,1);
    via.write(5,0);
    via.advance(2);
    assert(via.read(4,0,0)==0 && !(via.read(0,0,255)&128));
    via.advance(1);
    assert((via.read(13,0,0)&64) && via.read(4,0,0)==255);
    via.advance(1);
    assert(via.read(4,0,0)==1 && (via.read(0,0,0)&128));
    via.advance(5);
    assert(!(via.read(13,0,0)&64) && via.read(4,0,0)==255);
    via.write(11,192);
    via.write(5,0);
    via.advance(9);
    assert((via.read(0,0,0)&128) && (via.read(13,0,0)&64));
    via.advance(3);
    assert(!(via.read(0,0,0)&128));
    via.write(8,1);
    via.write(9,0);
    via.advance(2);
    assert(via.read(8,0,0)==0);
    via.advance(1);
    assert(via.read(13,0,0)&32);

    drive::write(0x1c00,7);
    assert(drive::halftrack==36);
    drive::write(0x1c00,0);
    drive::write(0x1c02,0x6f);
    drive::write(0x1c0c,0xee);
    drive::write(0x1c00,0x44);
    for (int i=0;i<4;++i) drive::advance(28);
    assert(drive::sync && !(drive::read(0x1c00)&128));
    drive::advance(28);
    assert(!drive::sync && drive::processor.fOverflow && drive::read(0x1c01)==0x52);
    drive::write(0x1c00,0x45);
    drive::write(0x1c00,0x46);
    assert(drive::halftrack==38);
    puts("1541 memory, IEC, VIA interrupt, GCR sync and stepper passed");
}

int main(int argc,char **argv) {
    D64 disk;
    std::ifstream image("games/games.d64",std::ios::binary);
    assert(disk.mount(image));
    checkDrive(disk);
    auto compare=[&](const char *name,const char *file) {
        std::ifstream in(std::string("games/")+file+".prg",std::ios::binary);
        std::vector<uint8_t> expected(std::istreambuf_iterator<char>(in),{});
        std::vector<uint8_t> bytes;
        assert(!expected.empty() && disk.load(name,bytes)==0 && bytes==expected);
    };
    compare("*","scroll");
    compare("sna?e","snake64");
    compare("2048","t2048");
    compare("shooter","space-shooter");
    compare("shooter15","space-shooter-15");
    compare("0:rocket","rocketlnd");
    compare("bitmap","bitmap");

    assert(argc==2);
    std::filesystem::path path=std::filesystem::path(argv[1])/"write.d64";
    std::filesystem::copy_file("games/games.d64",path);
    auto session=[&]() {
        D64 mounted;
        std::ifstream in(path,std::ios::binary);
        assert(mounted.mountFile(in,path.string()));
        return mounted;
    };
    // A rejected write must leave the emulated platter and host file alone.
    auto writable=session(),older=session();
    drive::mount(writable.rawImage(),dos1541Rom,&writable);
    // A disk exchange keeps the head position and uploaded RAM.
    // Beyond the replacement disk, reads must not expose old sectors.
    auto extendedPath=path.parent_path()/"extended.d64";
    std::filesystem::copy_file(path,extendedPath);
    std::filesystem::resize_file(extendedPath,802*256);
    std::ifstream input(extendedPath,std::ios::binary);
    D64 extended;
    assert(extended.mount(input));
    drive::insert(extended.rawImage(),&extended);
    assert(!drive::medium && drive::tracks[42].size()==6250);
    drive::ram[0x500]=77;
    drive::write(0x1c02,0x6f);
    auto step=[](int phase) {
        drive::write(0x1c00,4|(phase&3));
        for (int i=0;i<100;++i) drive::advance(32);
    };
    for (int i=1;i<=48;++i) step(i);
    assert(drive::halftrack==84);
    drive::write(0x1c00,0);
    drive::insert(writable.rawImage(),&writable);
    assert(drive::medium && drive::halftrack==84 && drive::ram[0x500]==77);
    drive::write(0x1c00,4);
    drive::advance(32);
    assert(!drive::sync && drive::byte==0x55 && drive::tracks[42].empty());
    for (int i=48;i>0;--i) step(i-1);
    drive::advance(32);
    assert(drive::halftrack==36);
    for (int i=0;i<400 && !drive::sync;++i) drive::advance(32);
    assert(drive::sync);
    puts("1541 extended-to-standard disk exchange passed");
    drive::mount(writable.rawImage(),dos1541Rom,&writable);
    auto originalTrack=drive::tracks[18];
    drive::writeHead=36;
    drive::writeStart=21;
    drive::output.assign(7,255);
    drive::output.insert(drive::output.end(),originalTrack.begin()+29,originalTrack.begin()+354);
    drive::output[10]=0; // illegal GCR code
    drive::finishWrite();
    assert(drive::tracks[18]==originalTrack);
    auto sidecar=path;
    sidecar.replace_extension(".saves.d64");
    assert(!std::filesystem::exists(sidecar));
    uint8_t data[260]={7};
    data[1]=1; // incorrect checksum
    drive::output.assign(7,255);
    drive::encode(drive::output,data,sizeof data);
    drive::finishWrite();
    assert(!std::filesystem::exists(sidecar));
    assert(drive::tracks[18]==originalTrack);
    assert(writable.writeSector(36,0,data)!=0);
    assert(writable.writeSector(18,19,data)!=0);
    assert(!writable.writeSector(18,0,writable.rawImage()+357*256));
    assert(older.writeSector(18,0,data)!=0);
    auto first=session(),stale=session();
    std::vector<uint8_t> full(173*254,0x57),readback;
    assert(!first.save("FULL",full));
    assert(first.save("OVERFLOW",{1,8})!=0);
    assert(stale.save("RACE",{1,8})!=0);
    assert(!session().load("FULL",readback) && readback==full);
    auto second=session();
    assert(!second.save("@0:FULL",{1,8,42}));
    assert(first.save("@0:FULL",{1,8,99})!=0);
    assert(!session().load("FULL",readback) && readback.size()==3 && readback[2]==42);
    assert(!second.save("NEXT",std::vector<uint8_t>(172*254,0x44)));
    assert(first.scratch("FULL")!=0); // stale view
    assert(second.scratch("N?XT")!=0);
    assert(!second.scratch("NEXT"));
    assert(!second.scratch("FULL"));
    assert(!session().save("RECOVERED",full)); // all 173 blocks reusable
    puts("D64 full disk, block recovery and stale session protection passed");
}
