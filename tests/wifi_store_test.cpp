#include "../wifi_credential_store.h"
#include "fakes/credential_filesystem.h"
#include <cassert>
#include <cstring>
#include <iostream>
using namespace provisioning;
static Credentials creds(const char* ssid){Credentials c{};std::strcpy(c.ssid,ssid);std::strcpy(c.password,"password123");return c;}
int main(){
    CredentialFilesystem fs;CredentialStore<CredentialFilesystem> store(fs);Credentials out{};
    assert(store.load(out)==LoadResult::Missing);
    assert(store.saveConfirmed(creds("old")));
    assert(store.load(out)==LoadResult::Found && std::strcmp(out.ssid,"old")==0);
    auto baseline=fs;
    for(size_t n=0;n<115;++n){
        auto broken=baseline;broken.writeLimit=n;CredentialStore<CredentialFilesystem> s(broken);
        assert(!s.saveConfirmed(creds("new")));
        CredentialStore<CredentialFilesystem> boot(broken);
        assert(boot.load(out)==LoadResult::Found && std::strcmp(out.ssid,"old")==0);
    }
    for(int mode=0;mode<3;++mode){
        auto broken=baseline;broken.failRename=mode==0;broken.damageOnFlush=mode==1;broken.failOpen=mode==2;
        CredentialStore<CredentialFilesystem> s(broken);assert(!s.saveConfirmed(creds("new")));
        broken.failOpen=false;CredentialStore<CredentialFilesystem> boot(broken);
        assert(boot.load(out)==LoadResult::Found && std::strcmp(out.ssid,"old")==0);
    }
    assert(store.saveConfirmed(creds("new")));
    assert(store.load(out)==LoadResult::Found && std::strcmp(out.ssid,"new")==0);
    auto committed=fs;
    fs.files["/wifi-1.bin"][30]^=1; // corrupt newest, recover old slot
    assert(store.load(out)==LoadResult::Found && std::strcmp(out.ssid,"old")==0);
    fs.files["/wifi-0.bin"].resize(5);
    assert(store.load(out)==LoadResult::Corrupt);
    for(int i=0;i<8;++i)assert(store.saveConfirmed(creds(i%2?"odd":"even")));
    assert(store.load(out)==LoadResult::Found && std::strcmp(out.ssid,"odd")==0);
    {
        auto uncertain=committed;uncertain.failOpenPath="/wifi-1.bin";
        const auto before=uncertain.files;CredentialStore<CredentialFilesystem> s(uncertain);
        assert(s.load(out)==LoadResult::Found && std::strcmp(out.ssid,"old")==0);
        assert(!s.saveConfirmed(creds("third"))); // unreadable newer slot must not be overwritten
        assert(uncertain.files==before);
    }
    {
        auto shortRead=baseline;shortRead.readLimit=0;CredentialStore<CredentialFilesystem> s(shortRead);
        assert(s.load(out)==LoadResult::IoError); // exact file length with failed read is I/O, not corruption
        assert(!s.saveConfirmed(creds("third")));
    }
    {
        auto metadata=baseline;CredentialStore<CredentialFilesystem> s(metadata);
        for(const char* name:{"second","third","fourth"})assert(s.saveConfirmed(creds(name)));
        metadata.failStat=true;assert(s.saveConfirmed(creds("fifth")));
        metadata.failStat=false;CredentialStore<CredentialFilesystem> boot(metadata);
        assert(boot.load(out)==LoadResult::Found && std::strcmp(out.ssid,"fifth")==0);
    }
    committed.files["/wifi-1.bin"][4]=99; // unknown version, not selected
    CredentialStore<CredentialFilesystem> unknown(committed);
    assert(unknown.load(out)==LoadResult::Found && std::strcmp(out.ssid,"old")==0);
    std::cout<<"wifi store: interrupted commits recover complete records\n";
}
