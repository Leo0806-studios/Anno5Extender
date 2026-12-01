#include "shutdown_fixture_api.hpp"
#include "fixture_api.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace sf=shutdown_fixture;
namespace ns=Anno5Proxy::Shutdown;
namespace fs=std::filesystem;
struct Event {unsigned tag;std::uint64_t a,b;};
static std::mutex events_lock;
static std::vector<Event> events;
extern "C" __declspec(dllexport) void __cdecl FixtureRecord(unsigned tag,std::uint64_t a,std::uint64_t b) {
    std::lock_guard lock(events_lock);events.push_back({tag,a,b});
}
static void expect(bool good,const char* message) {if(!good){std::fprintf(stderr,"FAIL: %s\n",message);ExitProcess(31);}}
static void clear_events(){std::lock_guard lock(events_lock);events.clear();}
static std::vector<unsigned> tags(){std::lock_guard lock(events_lock);std::vector<unsigned> out;for(auto e:events)out.push_back(e.tag);return out;}
static void sequence(std::initializer_list<unsigned> wanted){expect(tags()==std::vector<unsigned>(wanted),"shutdown/original ordering");}
template<class T>static T symbol(HMODULE module,const char* name){auto fn=reinterpret_cast<T>(GetProcAddress(module,name));expect(fn!=nullptr,name);return fn;}
static sf::Install install_hook;
static sf::Control close_hook,run_shutdown,run_inside_sdk;
static sf::Read read_hook;
static sf::Configure configure;
static sf::ReadLoader read_loader;
static sf::Hold hold_snapshot;
static A5ProxyRegisterHookFunction register_observer;
static A5ProxyGetFunctionInfoFunction get_observer_info;
static void(__cdecl* try_start_core)(const wchar_t*);
static void __cdecl no_op_observer(const A5ProxyUpdateArgs*,void*) {}
static std::array<std::uint64_t,4> arguments{0x1122334455667788ULL,0xFFEEDDCCBBAA55A5ULL,0x8877665544332211ULL,0xFEDCBA9876543210ULL};
static constexpr std::uint64_t native_result=0xFEDCBA9881234567ULL;
static std::atomic<unsigned> original_calls{},notification_calls{};
static bool original_throws{},notify_reenters{},notify_closes{},notify_runs_core{};
static DWORD notify_result{};
static HANDLE original_entered{},original_release{};
extern "C" std::uint64_t __fastcall OwnedAllowedCall(std::uint64_t,std::uint64_t,std::uint64_t,std::uint64_t);
extern "C" std::uint64_t __fastcall OwnedWrongCall(std::uint64_t,std::uint64_t,std::uint64_t,std::uint64_t);
extern "C" __declspec(noinline) std::uint64_t __fastcall OwnedReleaseBody(std::uint64_t a,std::uint64_t b,std::uint64_t c,std::uint64_t d) {
    expect(std::array<std::uint64_t,4>{a,b,c,d}==arguments,"all four raw64 argument positions preserved");
    expect(GetLastError()==fixture::incoming_error,"native original sees caller LastError");
    ++original_calls;fixture::record(fixture::native_original,a,b);
    if(original_entered)SetEvent(original_entered);
    if(original_release)expect(WaitForSingleObject(original_release,10000)==WAIT_OBJECT_0,"native original release event");
    SetLastError(fixture::outgoing_error);
    if(original_throws)throw fixture::OriginalException{0x5A17D0A1};
    return native_result;
}
static void call(bool correct=true) {
    SetLastError(fixture::incoming_error);
    const auto result=(correct?OwnedAllowedCall:OwnedWrongCall)(arguments[0],arguments[1],arguments[2],arguments[3]);
    expect(result==native_result,"all64 native return bits preserved");
    expect(GetLastError()==fixture::outgoing_error,"native original outgoing LastError preserved");
}
static DWORD __cdecl notify() noexcept {
    ++notification_calls;fixture::record(fixture::native_notification);
    if(notify_closes)expect(close_hook()==ERROR_BUSY,"Close from notification reports in-flight busy");
    if(notify_reenters)call();
    const auto result=notify_runs_core?run_shutdown():notify_result;
    SetLastError(0xDEAD);return result;
}
extern "C" __declspec(dllexport) DWORD __cdecl FixtureShutdownReenter(){return run_shutdown();}
static ns::Status status(){ns::Status s;read_hook(&s);return s;}
static sf::LoaderStatus loader_status(){sf::LoaderStatus s{};read_loader(&s);return s;}
struct Block {
    HANDLE entered=CreateEventW(nullptr,TRUE,FALSE,nullptr),release=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    Block(){expect(entered&&release,"owned events created");}
    ~Block(){CloseHandle(entered);CloseHandle(release);}
    void wait(){expect(WaitForSingleObject(entered,10000)==WAIT_OBJECT_0,"owned call entered");}
};
struct ProfileStorage {
    std::vector<unsigned char> data,code,caller,pdata,unwind;
    std::array<char,65> hash{};
    ns::FixtureProfile profile{};
    explicit ProfileStorage(const fs::path& path) {
        std::ifstream stream(path,std::ios::binary);expect(bool(stream),"profile file opened");
        data.assign(std::istreambuf_iterator<char>(stream),{});expect(data.size()>=sizeof(sf::FileProfile),"profile header length");
        sf::FileProfile header{};std::memcpy(&header,data.data(),sizeof(header));expect(header.magic==sf::profile_magic,"profile magic");
        std::size_t offset=sizeof(header);
        auto part=[&](std::vector<unsigned char>& out,std::size_t length){expect(length<=data.size()-offset,"profile span length");out.assign(data.begin()+offset,data.begin()+offset+length);offset+=length;};
        part(code,header.bodySize+32);part(caller,header.callerWindowSize);part(pdata,12);part(unwind,header.unwindSize);
        expect(offset==data.size(),"profile has no unexplained trailing bytes");std::memcpy(hash.data(),header.imageHash,65);
        profile={sizeof(profile),header.targetRva,header.bodySize,header.normalReturnRva,header.callerWindowRva,header.callerWindowSize,header.pdataRva,header.unwindRva,header.unwindSize,
            hash.data(),code.data(),caller.data(),pdata.data(),unwind.data()};
    }
};

int main(int argc,char** argv) {
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);expect(argc==3,"mode and profile file required");
    const std::string mode=argv[1];const auto folder=fs::absolute(fs::path(argv[0])).parent_path();
    HMODULE adapter=LoadLibraryExW((folder/L"OwnedShutdownHook.dll").c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    expect(adapter!=nullptr,"owned shutdown DLL loaded");
    install_hook=symbol<sf::Install>(adapter,"OwnedInstall");close_hook=symbol<sf::Control>(adapter,"OwnedClose");read_hook=symbol<sf::Read>(adapter,"OwnedRead");
    configure=symbol<sf::Configure>(adapter,"OwnedConfigureCore");run_shutdown=symbol<sf::Control>(adapter,"OwnedRunShutdown");run_inside_sdk=symbol<sf::Control>(adapter,"OwnedRunInsideSdk");
    read_loader=symbol<sf::ReadLoader>(adapter,"OwnedReadLoader");hold_snapshot=symbol<sf::Hold>(adapter,"OwnedHoldSnapshot");
    register_observer=symbol<A5ProxyRegisterHookFunction>(adapter,"OwnedRegister");
    get_observer_info=symbol<A5ProxyGetFunctionInfoFunction>(adapter,"OwnedGetInfo");
    try_start_core=symbol<void(__cdecl*)(const wchar_t*)>(adapter,"OwnedTryStartCore");
    ProfileStorage storage{fs::path(argv[2])};auto& profile=storage.profile;
    auto* target=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr))+profile.targetRva;
    const auto native_before=std::vector<unsigned char>(target,target+profile.bodySize);
    if(mode.rfind("guard-",0)==0) {
        DWORD old{};unsigned char changed{};bool modified=false;
        if(mode=="guard-hash")storage.hash[0]=storage.hash[0]=='0'?'1':'0';
        else if(mode=="guard-bytes")storage.code[16+5]^=1;
        else if(mode=="guard-adjacent")storage.code[0]^=1;
        else if(mode=="guard-caller")storage.caller[0]^=1;
        else if(mode=="guard-pdata")storage.pdata[4]^=1;
        else if(mode=="guard-unwind")storage.unwind[0]^=1;
        else if(mode=="guard-self-modified") {
            expect(VirtualProtect(target,profile.bodySize,PAGE_EXECUTE_READWRITE,&old)!=0,"owned target writable for negative guard case");
            changed=target[6];target[6]^=1;FlushInstructionCache(GetCurrentProcess(),target,profile.bodySize);modified=true;
        } else expect(false,"unknown guard case");
        const auto result=install_hook(notify,&profile);expect(result!=ERROR_SUCCESS,"modified profile/image/code rejected");
        expect(!status().installed,"guard rejection leaves target unhooked");
        if(modified){target[6]=changed;FlushInstructionCache(GetCurrentProcess(),target,profile.bodySize);DWORD ignored{};VirtualProtect(target,profile.bodySize,old,&ignored);}
        expect(std::equal(native_before.begin(),native_before.end(),target),"guard failure did not patch original target");
        call();expect(notification_calls==0 && original_calls==1,"rejected guard still leaves normal original forwarding");
        std::puts("PASS native guard");return 0;
    }
    if(mode.rfind("core-",0)==0) {
        HMODULE core=nullptr;
        if(mode!="core-no-module") {
            core=LoadLibraryExW((folder/L"Anno5Extender.dll").c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
            expect(core!=nullptr,"owned core fixture loaded");
        }
        std::uint32_t flags=7;
        if(mode=="core-before-init")flags=0;
        if(mode=="core-init-in-progress")flags=1;
        if(mode=="core-failed-init")flags=3;
        if(mode=="core-drain-busy")flags=0;
        configure(core,flags);
        using Count=unsigned(__cdecl*)();
        const auto count=core?symbol<Count>(core,"FixtureShutdownCalls"):nullptr;
        if(mode=="core-before-init" || mode=="core-no-module") {
            GUID observer_id{0x5A17D0A1,0x7810,0x4F19,{0x80,0x40,0x11,0x22,0x33,0x44,0x55,0x66}};
            auto reg=Anno5Proxy::Hooks::MakeUpdateRegistration(observer_id,no_op_observer,nullptr);
            expect(register_observer(&reg)==0,"observer may exist even without initialized core");
            expect(run_shutdown()==0 && loader_status().phase==2,"process exit closes observers even without core initialization");
            auto observer_info=Anno5Proxy::Hooks::MakeFunctionInfo();
            expect(get_observer_info(97,&observer_info)==0,"shutdown registry metadata available");
            expect((observer_info.capabilities&A5PROXY_CAP_DRAINING)!=0 && observer_info.activeRegistrations==0 && observer_info.retiringRegistrations==0,"pre-core shutdown drains and retires all observers");
            expect(register_observer(&reg)==ERROR_SHUTDOWN_IN_PROGRESS,"new observers rejected after shutdown");
            expect(run_shutdown()==0,"no-core shutdown remains idempotent");
            if(count)expect(count()==0,"core not called before initialization");
            try_start_core((folder/L"Anno5Extender.dll").c_str());
            if(core)expect(symbol<Count>(core,"FixtureCalls")()==0,"late core initialization skipped after shutdown");
            else expect(GetModuleHandleW(L"Anno5Extender.dll")==nullptr,"late core load skipped after no-module shutdown");
        } else if(mode=="core-init-in-progress") {
            expect(run_shutdown()==ERROR_BUSY && loader_status().phase==0,"initialization in progress is retryable busy");
            configure(core,7);expect(run_shutdown()==0 && count()==1,"shutdown can retry after initialization finishes");
        } else if(mode=="core-sdk-scope") {
            expect(run_inside_sdk()==ERROR_BUSY && count()==0,"SDK-scope shutdown rejected without invoking core");
            expect(run_shutdown()==0 && count()==1,"external shutdown allowed after SDK scope ends");
        } else if(mode=="core-drain" || mode=="core-drain-busy") {
            Block block;DWORD hold_result=ERROR_IO_PENDING;
            std::thread worker([&]{hold_result=hold_snapshot(block.entered,block.release);});block.wait();
            DWORD result=ERROR_IO_PENDING;
            if(mode=="core-drain-busy") {
                result=run_shutdown();expect(result==ERROR_BUSY && count()==0,"drain timeout remains retryable without core call");
                try_start_core((folder/L"Anno5Extender.dll").c_str());
                expect(symbol<Count>(core,"FixtureCalls")()==0,"drain-busy phase reset never reopens late core startup");
                SetEvent(block.release);worker.join();expect(hold_result==0,"held Update snapshot returned");
                expect(run_shutdown()==0 && count()==0 && loader_status().phase==2,"shutdown retries and closes registry after held snapshot exits without starting core");
            } else {
                std::thread stopper([&]{result=run_shutdown();});
                for(unsigned i=0;i<1000 && loader_status().phase==0;++i)Sleep(1);
                expect(loader_status().phase==1 && count()==0,"core shutdown waits for active Update scope");
                SetEvent(block.release);worker.join();stopper.join();expect(result==0 && hold_result==0 && count()==1,"core runs after drain");
            }
        } else if(mode=="core-native-before-original") {
            notify_runs_core=true;expect(install_hook(notify,&profile)==0,"native lifecycle hook installed");clear_events();call();
            sequence({fixture::native_notification,fixture::extender_shutdown,fixture::native_original});expect(count()==1,"core stops before native release begins");
            call();expect(count()==1 && notification_calls==1,"repeated native release never repeats core shutdown");expect(close_hook()==0,"native lifecycle close");
        } else {
            const auto wanted=mode=="core-failure"?ERROR_ACCESS_DENIED:mode=="core-busy"?ERROR_BUSY:mode=="core-missing-export"?ERROR_PROC_NOT_FOUND:ERROR_SUCCESS;
            const auto first=run_shutdown();expect(first==wanted,"recorded core shutdown result");
            expect(run_shutdown()==wanted && loader_status().phase==2,"shutdown attempt/result is retained without re-execution");
            expect(count()==(mode=="core-missing-export"?0U:1U),"core shutdown invoked at most once");
            if(mode=="core-reentry")expect(symbol<DWORD(__cdecl*)()>(core,"FixtureShutdownReentry")()==ERROR_BUSY,"core reentry receives busy");
        }
        std::puts("PASS core shutdown lifecycle");return 0;
    }
    if(mode=="native-reentry")notify_reenters=true;
    if(mode=="native-close-from-notify")notify_closes=true;
    if(mode=="native-notify-failure")notify_result=ERROR_ACCESS_DENIED;
    expect(install_hook(notify,&profile)==0,"valid owned profile installed");
    auto installed=status();expect(installed.installed && installed.enabled && installed.modulePinned,"hook installed/enabled/pinned");
    if(mode=="native-close") {
        expect(close_hook()==0,"logical close before calls");call();expect(notification_calls==0,"close suppresses notifications");
    } else if(mode=="native-wrong-caller") {
        call(false);expect(notification_calls==0 && original_calls==1,"wrong caller only forwards");call();expect(notification_calls==1,"normal caller notifies");
    } else if(mode=="native-unwind") {
        original_throws=true;bool caught=false;SetLastError(fixture::incoming_error);
        try{OwnedAllowedCall(arguments[0],arguments[1],arguments[2],arguments[3]);}catch(const fixture::OriginalException& e){caught=e.marker==0x5A17D0A1;}
        expect(caught && GetLastError()==fixture::outgoing_error,"original native exception and LastError propagate");
        expect(status().inFlight==0 && close_hook()==0,"native unwind retires in-flight lease");
    } else if(mode=="native-close-busy") {
        Block block;original_entered=block.entered;original_release=block.release;
        std::thread worker([]{call();});block.wait();expect(close_hook()==ERROR_BUSY,"close reports in-flight native call");
        SetEvent(block.release);worker.join();expect(close_hook()==0,"close retry after original completes");original_entered=original_release=nullptr;
    } else {
        call();
        if(mode=="native-reentry")sequence({fixture::native_notification,fixture::native_original,fixture::native_original});
        else sequence({fixture::native_notification,fixture::native_original});
        expect(notification_calls==1,"one notification");
        call();expect(notification_calls==1,"repeated release only forwards");
        expect(status().lastNotificationStatus==notify_result,"notification status recorded");
        expect(close_hook()==0,"logical hook close succeeds");
    }
    expect(close_hook()==0,"final logical hook close");
    expect(target[0]==0xE9,"close does not remove native detour");
    if(mode=="native-pin") {
        FreeLibrary(adapter);expect(GetModuleHandleW(L"OwnedShutdownHook.dll")!=nullptr,"hook code remains mapped after caller drops DLL reference");call();
    }
    std::puts("PASS native shutdown hook");return 0;
}
