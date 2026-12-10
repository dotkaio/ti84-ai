#pragma once
#include "Arduino.h"
#include <map>
#include <memory>
#include <set>
#include <vector>
constexpr const char *FILE_READ="r";
constexpr const char *FILE_WRITE="w";
struct MockFS {
    std::map<std::string,std::vector<uint8_t>> files;
    std::set<std::string> dirs;
    bool mountable=true, renameFails=false, writeFails=false;
    size_t formats=0;
};
inline MockFS mockFs;
class File {
    struct Handle {
        std::string path; size_t pos=0, next=0; bool dir=false;
        std::vector<std::string> children;
    };
    std::shared_ptr<Handle> h;
public:
    File()=default;
    File(const std::string &p,bool dir) : h(std::make_shared<Handle>()) {
        h->path=p;h->dir=dir;
        if(dir) for(const auto &f:mockFs.files)
            if(f.first.rfind(p+"/",0)==0) h->children.push_back(f.first);
    }
    explicit operator bool() const { return bool(h); }
    bool isDirectory() const { return h && h->dir; }
    const char *name() const { return h ? h->path.c_str() : ""; }
    size_t size() const { return h && !h->dir ? mockFs.files[h->path].size() : 0; }
    size_t read(uint8_t *data,size_t n) {
        if(!h || h->dir)return 0;
        auto &v=mockFs.files[h->path];n=std::min(n,v.size()-h->pos);
        memcpy(data,v.data()+h->pos,n);h->pos+=n;return n;
    }
    size_t write(const uint8_t *data,size_t n) {
        if(!h || h->dir)return 0;
        if(mockFs.writeFails)n=0;
        auto &v=mockFs.files[h->path];v.insert(v.end(),data,data+n);return n;
    }
    void flush() {}
    void close() {h.reset();}
    File openNextFile() {
        if(!h || !h->dir || h->next==h->children.size())return File();
        return File(h->children[h->next++],false);
    }
};
struct LittleFSFS {
    bool begin(bool,const char*,uint8_t,const char*) {return mockFs.mountable;}
    bool format() {++mockFs.formats;mockFs.files.clear();mockFs.dirs.clear();mockFs.mountable=true;return true;}
    bool exists(const String&p) {return exists(p.c_str());}
    bool exists(const char*p) {return mockFs.files.count(p)||mockFs.dirs.count(p);}
    bool mkdir(const char*p) {if(exists(p))return false;mockFs.dirs.insert(p);return true;}
    File open(const String&p,const char *mode=FILE_READ) {return open(p.c_str(),mode);}
    File open(const char*p,const char *mode=FILE_READ) {
        if(mockFs.dirs.count(p))return File(p,true);
        if(!strcmp(mode,FILE_WRITE)){mockFs.files[p].clear();return File(p,false);}
        return mockFs.files.count(p)?File(p,false):File();
    }
    bool rename(const String&a,const String&b) {
        if(mockFs.renameFails || !mockFs.files.count(a.c_str()) || exists(b))return false;
        mockFs.files[b.c_str()]=std::move(mockFs.files[a.c_str()]);mockFs.files.erase(a.c_str());return true;
    }
    bool remove(const String&p) {return mockFs.files.erase(p.c_str())==1;}
};
inline LittleFSFS LittleFS;
