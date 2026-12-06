#ifndef WIFI_CREDENTIAL_STORE_H
#define WIFI_CREDENTIAL_STORE_H
#include "wifi_credentials.h"
#include <limits>
namespace provisioning {
enum class LoadResult { Found,Missing,Corrupt,IoError };
template<class FS> class CredentialStore {
    FS& fs_; bool ioError_=false; int active_=-1; uint64_t sequence_=0;
    static const size_t size_=115;
    static const char* slot(int index){return index==0?"/wifi-0.bin":"/wifi-1.bin";}
    static uint32_t crc(const uint8_t* bytes,size_t n){
        uint32_t c=0xffffffffu;
        for(size_t i=0;i<n;++i){c^=bytes[i];for(int bit=0;bit<8;++bit)c=(c>>1)^((c&1)?0xedb88320u:0);}
        return ~c;
    }
    static void put(uint8_t* bytes,uint64_t value,size_t n){for(size_t i=0;i<n;++i){bytes[i]=uint8_t(value);value>>=8;}}
    static uint64_t get(const uint8_t* bytes,size_t n){uint64_t value=0;for(size_t i=0;i<n;++i)value|=uint64_t(bytes[i])<<(i*8);return value;}
    bool decode(const uint8_t* bytes,Credentials& c,uint64_t& sequence){
        if(std::memcmp(bytes,"WFC1",4)!=0 || bytes[4]!=1 || bytes[13]==0 || bytes[13]>32 || bytes[14]>64 || get(bytes+111,4)!=crc(bytes,111))return false;
        c=Credentials{};std::memcpy(c.ssid,bytes+15,bytes[13]);std::memcpy(c.password,bytes+47,bytes[14]);
        if(std::strlen(c.ssid)!=bytes[13] || std::strlen(c.password)!=bytes[14] || !validCredentials(c))return false;
        sequence=get(bytes+5,8);return sequence!=0;
    }
    LoadResult read(const char* path,Credentials& c,uint64_t& sequence){
        // exists() folds stat I/O errors into "missing". Non-truncating open
        // preserves existing data and creates only an empty placeholder if absent.
        auto file=fs_.open(path,"a+");if(!file)return LoadResult::IoError;
        if(file.size()==0){file.close();return LoadResult::Missing;}
        if(!file.seek(0)){file.close();return LoadResult::IoError;}
        uint8_t bytes[size_];
        if(file.size()!=size_){file.close();return LoadResult::Corrupt;}
        const int count=file.read(bytes,size_);file.close();
        if(count!=int(size_))return LoadResult::IoError;
        return decode(bytes,c,sequence)?LoadResult::Found:LoadResult::Corrupt;
    }
public:
    explicit CredentialStore(FS& fs):fs_(fs){}
    LoadResult load(Credentials& result){
        active_=-1;sequence_=0;ioError_=false;bool corrupt=false,io=false;
        result=Credentials{};
        for(int i=0;i<2;++i){Credentials c{};uint64_t seq=0;const auto status=read(slot(i),c,seq);
            corrupt|=status==LoadResult::Corrupt;io|=status==LoadResult::IoError;
            if(status==LoadResult::Found && (active_<0 || seq>sequence_)){active_=i;sequence_=seq;result=c;}
        }
        ioError_=io;
        if(active_>=0)return LoadResult::Found;
        return io?LoadResult::IoError:corrupt?LoadResult::Corrupt:LoadResult::Missing;
    }
    bool saveConfirmed(const Credentials& c){
        if(!validCredentials(c))return false;
        Credentials previous{};const auto status=load(previous);
        if(status==LoadResult::IoError || ioError_ || sequence_==std::numeric_limits<uint64_t>::max())return false;
        uint8_t bytes[size_]{};std::memcpy(bytes,"WFC1",4);bytes[4]=1;put(bytes+5,sequence_+1,8);
        bytes[13]=uint8_t(std::strlen(c.ssid));bytes[14]=uint8_t(std::strlen(c.password));
        std::memcpy(bytes+15,c.ssid,bytes[13]);std::memcpy(bytes+47,c.password,bytes[14]);put(bytes+111,crc(bytes,111),4);
        auto file=fs_.open("/wifi-new.tmp","w");if(!file)return false;
        const bool written=file.write(bytes,size_)==size_;file.flush();file.close();if(!written)return false;
        Credentials checked{};uint64_t checkedSeq=0;
        if(read("/wifi-new.tmp",checked,checkedSeq)!=LoadResult::Found || checkedSeq!=sequence_+1 ||
           std::strcmp(checked.ssid,c.ssid)!=0 || std::strcmp(checked.password,c.password)!=0)return false;
        return fs_.rename("/wifi-new.tmp",slot(active_==0?1:0));
    }
};
}
#endif
