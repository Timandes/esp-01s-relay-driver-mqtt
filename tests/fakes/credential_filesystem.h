#ifndef CREDENTIAL_FILESYSTEM_FAKE_H
#define CREDENTIAL_FILESYSTEM_FAKE_H
#include <map>
#include <string>
#include <vector>
#include <algorithm>
#include <cstring>
struct CredentialFilesystem {
    std::map<std::string,std::vector<uint8_t>> files;
    std::string failOpenPath;size_t readLimit=10000;
    size_t writeLimit=10000; bool failOpen=false,failRename=false,damageOnFlush=false,failStat=false;
    struct File {
        CredentialFilesystem* fs=nullptr; std::string name; size_t offset=0; bool writing=false;
        explicit operator bool() const{return fs!=nullptr;}
        size_t size(){return fs->files[name].size();}
        size_t write(const uint8_t* bytes,size_t n){n=std::min(n,fs->writeLimit);fs->files[name].assign(bytes,bytes+n);return n;}
        int read(uint8_t* bytes,size_t n){auto& data=fs->files[name];n=std::min(std::min(n,data.size()-offset),fs->readLimit);std::memcpy(bytes,data.data()+offset,n);offset+=n;return static_cast<int>(n);}
        bool seek(size_t position){if(position>size())return false;offset=position;return true;}
        void flush(){if(writing && fs->damageOnFlush && !fs->files[name].empty())fs->files[name][0]^=1;}
        void close(){}
    };
    bool exists(const char* name){return !(failStat && (std::strcmp(name,"/wifi-0.bin")==0 || std::strcmp(name,"/wifi-1.bin")==0)) && files.count(name)!=0;}
    File open(const char* name,const char* mode){
        if(failOpen || failOpenPath==name)return {};
        if(*mode=='r' && !files.count(name))return {};
        if(*mode=='a' && !files.count(name))files[name]={};
        File f;f.fs=this;f.name=name;f.writing=*mode=='w';if(f.writing)files[name].clear();return f;
    }
    bool rename(const char* from,const char* to){if(failRename)return false;files[to]=files.at(from);files.erase(from);return true;}
};
#endif
