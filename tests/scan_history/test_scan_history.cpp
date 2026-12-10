#include <cassert>
#include <iostream>
#include "../../src/chat_store.h"

static std::string json(const char *title="Linear equation") {
    return std::string(R"({"needs_retake":false,"title":")")+title+
        R"(","problem":"Solve 2x + 3 = 11.","answer":"x = 4","steps":"1. Subtract 3: 2x = 8.\n2. Divide by 2: x = 4."})";
}
static String document() {
    ScanDocument::Document doc;
    std::string error, wire;
    assert(ScanDocument::parse(json(),doc,error));
    assert(ScanDocument::encode(doc,wire));
    return String(wire.data(),wire.size());
}
static void reset(bool mountable=true,bool erased=true) {
    if(ChatStore::mutex) delete ChatStore::mutex;
    ChatStore::mutex=nullptr;ChatStore::mounted=false;ChatStore::count=0;
    ChatStore::nextId=1;ChatStore::entries={};ChatStore::lastError="";
    mockFs={};mockFs.mountable=mountable;
    mockPartition.assign(2048,erased?0xff:0x21);mockLockFails=false;
}
static void reboot() {
    delete ChatStore::mutex;ChatStore::mutex=nullptr;ChatStore::mounted=false;
    ChatStore::count=0;ChatStore::nextId=1;ChatStore::entries={};
    ChatStore::init();
}
int main() {
    ScanDocument::Document doc;
    std::string error,wire;
    assert(ScanDocument::parse(json(),doc,error));
    assert(doc.answer=="x = 4" && doc.title=="Linear equation");
    assert(ScanDocument::encode(doc,wire));
    ScanDocument::Document restored;
    assert(ScanDocument::decode(wire,restored) && restored.steps==doc.steps);
    assert(!ScanDocument::decode(wire+"junk",restored));
    assert(!ScanDocument::decode(wire.substr(0,wire.size()-1),restored));
    assert(!ScanDocument::parse("not JSON",doc,error));
    assert(!ScanDocument::parse(R"({"needs_retake":false})",doc,error));
    assert(!ScanDocument::parse(R"({"needs_retake":"false","title":"a","problem":"b","answer":"c","steps":"d"})",doc,error));
    assert(!ScanDocument::parse(json(std::string(65,'x').c_str()),doc,error));
    assert(ScanDocument::parse(json(""),doc,error) && doc.title=="Solve 2x + 3 = 11.");
    assert(ScanDocument::parse("\x60\x60\x60json\n"+json()+"\n\x60\x60\x60",doc,error));
    assert(!ScanDocument::parse("\x60\x60\x60xml\n"+json()+"\n\x60\x60\x60",doc,error));
    assert(!ScanDocument::parse(json("unsafe\\u0000suffix"),doc,error));
    assert(!ScanDocument::parse(json("unsupported\\u25a0"),doc,error));
    assert(ScanDocument::parse(json("x\\u00b2 \\u2264 4"),doc,error) && doc.title=="x^2 <= 4");
    assert(ScanDocument::parse(R"({"needs_retake":true,"title":"Retake","problem":"Move closer.","answer":"fake","steps":"fake"})",doc,error));
    assert(doc.needsRetake && doc.answer.empty() && doc.steps.empty());
    assert(!ScanDocument::encode(doc,wire));
    doc={std::string(64,'a'),std::string(1024,'p'),std::string(1024,'a'),std::string(3968,'s'),false};
    assert(ScanDocument::encode(doc,wire) && wire.size()<=ScanDocument::kMaxDocument);
    assert(ScanDocument::decode(wire,restored));
    doc.steps+='s';assert(!ScanDocument::encode(doc,wire));
    assert(ScanDocument::checksum(reinterpret_cast<const uint8_t*>("123456789"),9)==0xcbf43926u);

    reset(false,false);
    mockFs.files["/foreign.bin"]={1,2,3};
    ChatStore::init();
    assert(!ChatStore::available() && mockFs.formats==0 && mockFs.files.count("/foreign.bin"));
    reset(false,true);
    ChatStore::init();
    assert(ChatStore::available() && mockFs.formats==1 && ChatStore::size()==0);
    String encoded=document(), storageError, opened, title;
    uint32_t id=0;
    std::vector<uint8_t> firstRecord;
    for(int n=1;n<=51;++n) {
        assert(ChatStore::append(encoded,id,storageError) && id==static_cast<uint32_t>(n));
        if(n==1)firstRecord=mockFs.files["/cgpt/0000000001.cgt"];
    }
    assert(ChatStore::size()==50 && !mockFs.files.count("/cgpt/0000000001.cgt"));
    assert(ChatStore::entry(0,id,title) && id==51 && std::string(title.c_str())=="Linear equation");
    assert(ChatStore::entry(49,id,title) && id==2);
    assert(!ChatStore::entry(50,id,title));
    assert(ChatStore::open(51,opened,storageError) && opened.length()==encoded.length());
    assert(!memcmp(opened.c_str(),encoded.c_str(),encoded.length()));
    // Simulate reset between durable rename and retention cleanup.
    mockFs.files["/cgpt/0000000001.cgt"]=firstRecord;
    reboot();
    assert(ChatStore::size()==50 && ChatStore::nextId==52);
    assert(!mockFs.files.count("/cgpt/0000000001.cgt"));
    mockFs.renameFails=true;
    assert(!ChatStore::append(encoded,id,storageError) && id==0 && ChatStore::size()==50);
    assert(!mockFs.files.count("/cgpt/0000000052.tmp"));
    assert(ChatStore::open(51,opened,storageError));
    mockFs.renameFails=false;mockFs.writeFails=true;
    assert(!ChatStore::append(encoded,id,storageError) && id==0 && ChatStore::size()==50);
    assert(!mockFs.files.count("/cgpt/0000000053.tmp"));
    mockFs.writeFails=false;
    mockFs.files["/cgpt/0000000051.cgt"][22]^=1;
    assert(!ChatStore::open(51,opened,storageError));
    reboot();
    assert(ChatStore::size()==49 && ChatStore::nextId==52);
    assert(mockFs.files.count("/cgpt/0000000051.cgt"));
    mockFs.files["/cgpt/0000000052.tmp"]={7,8,9};
    assert(ChatStore::append(encoded,id,storageError) && id==53);
    assert(mockFs.files["/cgpt/0000000052.tmp"]==std::vector<uint8_t>({7,8,9}));
    reboot();
    assert(ChatStore::nextId==54);
    uint32_t snapshotIds[50];String snapshotTitles[50];size_t snapshotCount=0;
    assert(ChatStore::snapshot(snapshotIds,snapshotTitles,50,snapshotCount));
    assert(snapshotCount==50 && snapshotIds[0]==53);
    assert(ChatStore::append(encoded,id,storageError) && id==54);
    assert(snapshotIds[0]==53);
    assert(!ChatStore::snapshot(snapshotIds,snapshotTitles,1,snapshotCount) && snapshotCount==0);
    mockLockFails=true;
    assert(!ChatStore::open(54,opened,storageError));
    mockLockFails=false;
    std::cout<<"Scan/history passed: structured parsing, math symbols, document bounds, CRC, flash preservation, retention, atomic writes, recovery, collisions, snapshots and lock failures.\n";
}
