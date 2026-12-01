#include "HookApi.h"
#include "fixture_api.hpp"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace h = Anno5Proxy::Hooks;
namespace fs = std::filesystem;
struct Event { unsigned tag; std::uint64_t a, b; };
static std::mutex event_lock;
static std::vector<Event> events;
static int non_callback_data;
extern "C" __declspec(dllexport) void __cdecl FixtureRecord(unsigned event, std::uint64_t a, std::uint64_t b) {
    std::lock_guard guard(event_lock); events.push_back({event,a,b});
}
static void expect(bool value, const char* what) {
    if (!value) { std::fprintf(stderr,"FAIL: %s\n",what); ExitProcess(21); }
}
static std::vector<unsigned> tags() {
    std::lock_guard guard(event_lock);
    std::vector<unsigned> result; for (auto e:events) result.push_back(e.tag); return result;
}
static void clear_events() { std::lock_guard guard(event_lock); events.clear(); }
static void sequence(std::initializer_list<unsigned> expected) {
    expect(tags()==std::vector<unsigned>(expected),"pre/original/post event order");
}
template<class T> static T symbol(HMODULE module,const char* name) {
    auto result=reinterpret_cast<T>(GetProcAddress(module,name)); expect(result!=nullptr,name); return result;
}
using Init = std::int32_t(__cdecl*)(std::uint32_t,std::uint32_t);
using Update = std::int32_t(__cdecl*)(void*);
using Count = unsigned(__cdecl*)();
static A5ProxyRegisterHookFunction register_hook;
static A5ProxyUnregisterHookFunction unregister_hook;
static A5ProxyGetFunctionInfoFunction get_info;
static Update update;
static GUID uid(unsigned n) { return {0xA5200000U+n,0xF17E,0x40A5,{0x8A,0x73,0x11,0x22,0x33,0x44,0x55,0x66}}; }
static DWORD add(const h::Registration& reg) {
    SetLastError(0xA5E1); auto result=register_hook(&reg);
    expect(GetLastError()==0xA5E1,"Register preserves LastError"); return result;
}
static DWORD remove(const GUID& id,unsigned function=A5PROXY_FUNCTION_UPDATE) {
    SetLastError(0xA5E1); auto result=unregister_hook(function,&id);
    expect(GetLastError()==0xA5E1,"Unregister preserves LastError"); return result;
}
static h::FunctionInfo info(unsigned function) {
    auto value=h::MakeFunctionInfo(); SetLastError(0xA5E1);
    expect(get_info(function,&value)==ERROR_SUCCESS,"GetFunctionInfo succeeds");
    expect(GetLastError()==0xA5E1,"GetFunctionInfo preserves LastError"); return value;
}
struct Cookie {
    unsigned pre{fixture::pre_a},post{fixture::post_a};
    void* expected_context{};
    GUID id{uid(1)};
    bool self_remove{},register_inside{},recurse{},throw_pre{},throw_post{};
    std::atomic<unsigned> pres{},posts{};
};
static thread_local bool nested_callback = false;
static void __cdecl before(const h::UpdateArgs* args,void* opaque) {
    auto& c=*static_cast<Cookie*>(opaque);
    expect(args!=nullptr,"pre argument record");
    expect(!c.expected_context || args->context==c.expected_context,"pre exact borrowed context");
    expect(GetLastError()==fixture::incoming_error,"pre sees original incoming LastError");
    ++c.pres; fixture::record(c.pre,reinterpret_cast<std::uintptr_t>(args->context));
    if (c.self_remove) expect(remove(c.id)==ERROR_BUSY,"self unregister defers release");
    if (c.register_inside) {
        auto r=h::MakeUpdateRegistration(uid(300),before,nullptr,&c);
        expect(add(r)==ERROR_BUSY,"registration inside callback rejected");
    }
    if (c.recurse) {
        expect(!nested_callback,"nested Update must suppress observers");
        nested_callback=true; SetLastError(fixture::incoming_error);
        const auto result=update(args->context);
        expect(static_cast<std::uint32_t>(result)==static_cast<std::uint32_t>(static_cast<fixture::Context*>(args->context)->result),"nested original forwarding");
        expect(GetLastError()==fixture::outgoing_error,"nested original LastError");
        nested_callback=false;
    }
    SetLastError(0xDEAD);
    if (c.throw_pre) throw std::runtime_error("owned pre callback failure");
}
static void __cdecl after(const h::UpdateArgs* args,std::int32_t result,void* opaque) {
    auto& c=*static_cast<Cookie*>(opaque);
    expect(args!=nullptr,"post argument record");
    expect(!c.expected_context || args->context==c.expected_context,"post exact borrowed context");
    expect(GetLastError()==fixture::outgoing_error,"post sees original outgoing LastError");
    expect(static_cast<std::uint32_t>(result)==static_cast<std::uint32_t>(static_cast<fixture::Context*>(args->context)->result),"post full result bits");
    ++c.posts; fixture::record(c.post,reinterpret_cast<std::uintptr_t>(args->context),static_cast<std::uint32_t>(result));
    if (c.register_inside) {
        auto r=h::MakeUpdateRegistration(uid(301),before,nullptr,&c);
        expect(add(r)==ERROR_BUSY,"registration inside post callback rejected");
    }
    SetLastError(0xDEAD);
    if (c.throw_post) throw std::runtime_error("owned post callback failure");
}
static h::Registration registration(Cookie& c,h::UpdatePre pre=before,h::UpdatePost post=after) {
    return h::MakeUpdateRegistration(c.id,pre,post,&c);
}
static void call(fixture::Context& context) {
    SetLastError(fixture::incoming_error); const auto result=update(&context);
    expect(static_cast<std::uint32_t>(result)==static_cast<std::uint32_t>(context.result),"exact original32-bit result");
    expect(GetLastError()==fixture::outgoing_error,"Update preserves original outgoing LastError");
}
struct Handles {
    HANDLE entered=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    HANDLE release=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    Handles() { expect(entered&&release,"owned blocking events"); }
    ~Handles() { CloseHandle(entered);CloseHandle(release); }
    void wait() { expect(WaitForSingleObject(entered,10000)==WAIT_OBJECT_0,"original entered before concurrent control operation"); }
};

int main(int argc,char** argv) {
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);
    expect(argc==2,"fixture mode required"); const std::string mode=argv[1];
    const fs::path folder=fs::absolute(fs::path(argv[0])).parent_path();
    HMODULE proxy=LoadLibraryExW((folder/L"upc_r2_loader64.dll").c_str(),nullptr,
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    expect(proxy!=nullptr,"load owned fixture proxy");
    register_hook=symbol<A5ProxyRegisterHookFunction>(proxy,"A5Proxy_RegisterHook");
    unregister_hook=symbol<A5ProxyUnregisterHookFunction>(proxy,"A5Proxy_UnregisterHook");
    get_info=symbol<A5ProxyGetFunctionInfoFunction>(proxy,"A5Proxy_GetFunctionInfo");
    update=symbol<Update>(proxy,"UPC_Update"); auto init=symbol<Init>(proxy,"UPC_Init");
    if (mode=="metadata" || mode=="invalid") {
        expect(GetModuleHandleW(L"upc_r2_loader64_anno_original.dll")==nullptr,"control API does not load backend");
        auto current=info(A5PROXY_FUNCTION_UPDATE);
        expect(!std::strcmp(current.name,"UPC_Update") && current.signature==A5PROXY_SIGNATURE_UPDATE_CONTEXT_I32,"typed Update metadata");
        expect(current.capabilities&A5PROXY_CAP_OBSERVABLE,"Update observable");
        expect(current.capacity==32 && current.activeRegistrations==0,"initial registry capacity/state");
        current=info(A5PROXY_FUNCTION_INIT);
        expect(current.capabilities&A5PROXY_CAP_LIFECYCLE_SPECIAL,"Init lifecycle-special metadata");
        expect(!(current.capabilities&A5PROXY_CAP_OBSERVABLE),"Init not admitted");
        for (unsigned i=1;i<=101;++i) expect(info(i).name[0]!=0,"retained export metadata name");
        if (mode=="invalid") {
            Cookie c;auto reg=registration(c);
            expect(register_hook(nullptr)==ERROR_INVALID_PARAMETER,"null registration rejected");
            reg.size=0;expect(add(reg)==ERROR_INVALID_PARAMETER,"bad registration size");reg=registration(c);
            ++reg.abiVersion;expect(add(reg)==ERROR_REVISION_MISMATCH,"ABI mismatch");reg=registration(c);
            reg.uid={};expect(add(reg)==ERROR_INVALID_PARAMETER,"zero GUID rejected");reg=registration(c);
            reg.pre=reg.post=nullptr;expect(add(reg)==ERROR_INVALID_PARAMETER,"empty callbacks rejected");reg=registration(c);
            reg.signature=A5PROXY_SIGNATURE_UNKNOWN;expect(add(reg)==ERROR_INVALID_PARAMETER,"wrong signature rejected");reg=registration(c);
            reg.functionId=A5PROXY_FUNCTION_INIT;expect(add(reg)==ERROR_NOT_SUPPORTED,"Init registration rejected");reg=registration(c);
            reg.functionId=12345;expect(add(reg)==ERROR_NOT_SUPPORTED,"unknown function rejected");reg=registration(c);
            reg.pre=reinterpret_cast<A5ProxyRawHook>(&non_callback_data);reg.post=nullptr;
            expect(add(reg)==ERROR_INVALID_ADDRESS,"data pointer is not executable callback");
            expect(unregister_hook(97,nullptr)==ERROR_INVALID_PARAMETER,"null unregister UUID rejected");
            expect(remove(uid(9999))==ERROR_NOT_FOUND,"unknown registration reports not found");
            reg=registration(c);expect(add(reg)==ERROR_SUCCESS,"valid control-plane registration before Init");
            expect(remove(c.id)==ERROR_SUCCESS,"remove uncalled registration");
        }
        expect(GetModuleHandleW(L"upc_r2_loader64_anno_original.dll")==nullptr,"metadata/register never touches backend");
        std::puts("PASS control-plane");return 0;
    }
    if (mode=="cold-update" || mode=="backend-reentry") {
        fixture::Context cold;cold.result=static_cast<std::int32_t>(0x81234567U);
        Cookie c;c.expected_context=&cold;expect(add(registration(c))==0,"register before backend resolution");
        call(cold);sequence({fixture::pre_a,fixture::backend_update,fixture::post_a});
        expect(GetModuleHandleW(L"Anno5Extender.dll")==nullptr,"cold Update never initializes extender");
        expect(remove(c.id)==0,"remove cold Update observer");
        expect(mode!="backend-reentry","backend resolver reentry must fail fast");return 0;
    }
    if (mode=="bad-hash" || mode=="missing-backend") {
        SetLastError(fixture::incoming_error);init(1,2);
        expect(false,"invalid backend must fail before original Init");
    }
    auto invoke_init=[&](std::uint32_t a,std::uint32_t b,std::int32_t expected) {
        SetLastError(fixture::incoming_error);expect(init(a,b)==expected,"Init original result unchanged");
        expect(GetLastError()==fixture::outgoing_error,"Init original LastError unchanged");
        std::lock_guard guard(event_lock);
        expect(std::any_of(events.begin(),events.end(),[&](auto e){return e.tag==fixture::backend_init&&e.a==a&&e.b==b;}),"exact original Init arguments");
    };
    if (mode=="startup-concurrent") {
        std::vector<std::thread> workers;
        for (unsigned i=0;i<16;++i) workers.emplace_back([&,i]{invoke_init(0xF1230000U+i,0x80000001U,0);});
        for (auto& t:workers)t.join();
    } else invoke_init(0xF1234567U,0x8DEF0123U,mode=="startup-nonzero"?3:0);
    auto backend=GetModuleHandleW(L"upc_r2_loader64_anno_original.dll");expect(backend!=nullptr,"owned backend loaded");
    const auto bad_error=symbol<Count>(backend,"FixtureBadError");
    auto extender=GetModuleHandleW(L"Anno5Extender.dll");
    if (mode=="startup-nonzero" || mode=="startup-missing") expect(extender==nullptr,"extender not loaded for nonzero/missing case");
    else expect(extender!=nullptr && symbol<Count>(extender,"FixtureCalls")()==1,"extender startup attempted once after zero");
    if (mode=="startup-late-register") {
        expect(symbol<DWORD(__cdecl*)()>(extender,"FixtureLateStatus")()==0,"Extender_Init may register Update outside SDK scope");
        clear_events();fixture::Context own;own.result=static_cast<std::int32_t>(0xF17ECA11U);call(own);
        sequence({fixture::plugin_pre,fixture::backend_update,fixture::plugin_post});
        expect(remove(fixture::late_uid)==0,"remove late startup registration");
        expect(bad_error()==0,"startup registration preserves SDK error boundary");return 0;
    }
    if (mode.rfind("startup-",0)==0) {
        invoke_init(0xFFFFFFFFU,0x80000000U,mode=="startup-nonzero"?3:0);
        if (extender)expect(symbol<Count>(extender,"FixtureCalls")()==1,"repeat Init never restarts extender");
        expect(bad_error()==0,"Init original args/error boundary");
        std::puts("PASS startup unchanged");return 0;
    }
    clear_events();fixture::Context context;context.result=static_cast<std::int32_t>(0xF1234567U);
    Cookie a,b;b.id=uid(2);b.pre=fixture::pre_b;b.post=fixture::post_b;
    a.expected_context=&context;b.expected_context=&context;
    if (mode=="no-shutdown-on-uninit" || mode=="no-shutdown-on-detach") {
        const auto shutdown_count=symbol<Count>(extender,"FixtureShutdownCalls");
        expect(shutdown_count()==0,"core shutdown not synthesized during Init");
        if(mode=="no-shutdown-on-uninit")symbol<void(__cdecl*)()>(proxy,"UPC_Uninit")();
        else {
            FreeLibrary(proxy);
            expect(GetModuleHandleW(L"upc_r2_loader64.dll")==nullptr,"owned proxy detached for no-DllMain-shutdown check");
        }
        expect(shutdown_count()==0,"no core shutdown from forwarded Uninit or DllMain detach");
        std::puts("PASS no late implicit shutdown");return 0;
    }
    if (mode=="no-hooks") {
        for (auto bits:{0U,1U,0x7FFFFFFFU,0x80000000U,0xFFFFFFFFU,0xF1234567U}) { context.result=static_cast<std::int32_t>(bits);call(context); }
        expect(tags()==std::vector<unsigned>(6,fixture::backend_update),"no callbacks without registrations");
    } else if (mode=="phase-order" || mode=="callback-throws") {
        if (mode=="callback-throws")a.throw_pre=a.throw_post=true;
        expect(add(registration(a))==0 && add(registration(b))==0,"two registrations");
        call(context);sequence({fixture::pre_a,fixture::pre_b,fixture::backend_update,fixture::post_a,fixture::post_b});
        expect(remove(a.id)==0 && remove(b.id)==0,"remove phase callbacks");
    } else if (mode=="stable-reuse") {
        Cookie c;c.id=uid(3);c.pre=16;c.post=17;c.expected_context=&context;
        expect(add(registration(a))==0 && add(registration(b))==0,"initial sequence registrations");
        expect(remove(a.id)==0 && add(registration(c))==0,"reuse vacant record after final removal");
        call(context);sequence({fixture::pre_b,16,fixture::backend_update,fixture::post_b,17});
        expect(remove(b.id)==0 && remove(c.id)==0,"remove reused sequence registrations");
    } else if (mode=="pre-post-only") {
        expect(add(registration(a,before,nullptr))==0 && add(registration(b,nullptr,after))==0,"one-sided observers accepted");
        call(context);sequence({fixture::pre_a,fixture::backend_update,fixture::post_b});
        expect(remove(a.id)==0 && remove(b.id)==0,"remove one-sided callbacks");
    } else if (mode=="duplicate") {
        expect(add(registration(a))==0,"initial UUID");expect(add(registration(a))==ERROR_ALREADY_EXISTS,"duplicate UUID rejected");
        auto reg=registration(a);reg.functionId=A5PROXY_FUNCTION_INIT;
        expect(add(reg)==ERROR_NOT_SUPPORTED,"same UUID unsupported function does not affect Update");
        call(context);sequence({fixture::pre_a,fixture::backend_update,fixture::post_a});expect(remove(a.id)==0,"remove UUID");
    } else if (mode=="capacity") {
        for (unsigned i=0;i<32;++i) { auto reg=registration(a);reg.uid=uid(i+10);expect(add(reg)==0,"capacity admission"); }
        auto reg=registration(a);reg.uid=uid(999);expect(add(reg)==ERROR_NO_SYSTEM_RESOURCES,"capacity overflow rejected");
        expect(info(97).activeRegistrations==32,"reported capacity");
        for (unsigned i=0;i<32;++i)expect(remove(uid(i+10))==0,"capacity cleanup");
    } else if (mode=="self-unregister" || mode=="register-inside-callback") {
        a.self_remove=mode=="self-unregister";a.register_inside=!a.self_remove;
        expect(add(registration(a))==0,"register control callback");call(context);
        sequence({fixture::pre_a,fixture::backend_update,fixture::post_a});
        if (a.self_remove) { clear_events();call(context);sequence({fixture::backend_update});expect(info(97).retiringRegistrations==1,"retiring UUID retained"); }
        expect(remove(a.id)==0,"outside-SDK final removal");
    } else if (mode=="recursion") {
        a.recurse=true;expect(add(registration(a))==0,"register recursion observer");call(context);
        sequence({fixture::pre_a,fixture::backend_update,fixture::backend_update,fixture::post_a});
        expect(a.pres==1 && a.posts==1,"only outer call observed");expect(remove(a.id)==0,"remove recursion observer");
    } else if (mode=="original-throws") {
        context.throw_original=true;expect(add(registration(a))==0,"register unwind observer");
        bool caught=false;SetLastError(fixture::incoming_error);
        try { update(&context); } catch (const fixture::OriginalException& e) { caught=e.marker==0xF17ECA11; }
        expect(caught,"original C++ exception unchanged");expect(GetLastError()==fixture::outgoing_error,"original exception LastError");
        sequence({fixture::pre_a,fixture::backend_update});expect(a.posts==0,"no post after original exception");
        const auto before_remove=info(97);
        const auto probe_status=add(registration(b));
        if (probe_status==ERROR_SUCCESS) expect(remove(b.id)==0,"remove unwind control probe");
        const auto removal_status=remove(a.id);
        if (removal_status!=ERROR_SUCCESS) std::fprintf(stderr,
            "UNWIND DIAGNOSTIC: register probe=%lu unregister=%lu live=%u retiring=%u\n",
            static_cast<unsigned long>(probe_status),static_cast<unsigned long>(removal_status),
            before_remove.activeRegistrations,before_remove.retiringRegistrations);
        expect(removal_status==0,"unwind releases snapshot");
    } else if (mode=="unregister-inflight" || mode=="register-during-call") {
        Handles block;context.entered=block.entered;context.release=block.release;
        expect(add(registration(a))==0,"register blocking observer");std::thread worker([&]{call(context);});block.wait();
        if (mode=="unregister-inflight") {
            expect(remove(a.id)==ERROR_BUSY,"in-flight logical removal reports busy");
            expect(add(registration(a))==ERROR_ALREADY_EXISTS,"retiring UUID remains reserved");
            auto state=info(97);expect(state.activeRegistrations==0 && state.retiringRegistrations==1,"retiring state visible");
        } else expect(add(registration(b))==0,"external registration while original active");
        SetEvent(block.release);worker.join();sequence({fixture::pre_a,fixture::backend_update,fixture::post_a});
        clear_events();context.entered=context.release=nullptr;call(context);
        if (mode=="unregister-inflight") {
            sequence({fixture::backend_update});expect(remove(a.id)==0,"retry finishes removal");
            expect(add(registration(a))==0 && remove(a.id)==0,"UUID reusable only after removal success");
        } else {
            sequence({fixture::pre_a,fixture::pre_b,fixture::backend_update,fixture::post_a,fixture::post_b});
            expect(remove(a.id)==0 && remove(b.id)==0,"remove snapshot observers");
        }
    } else if (mode=="concurrent") {
        a.expected_context=b.expected_context=nullptr;
        expect(add(registration(a))==0 && add(registration(b))==0,"register concurrent observers");
        std::vector<std::thread> workers;
        for (unsigned i=0;i<8;++i) workers.emplace_back([i]{fixture::Context own;for(unsigned j=0;j<100;++j){own.result=static_cast<std::int32_t>(0x80000000U^(i<<16)^j);call(own);}});
        for(auto& t:workers)t.join();
        expect(a.pres==800 && a.posts==800 && b.pres==800 && b.posts==800,"concurrent callback completion");
        auto state=info(97);expect(state.activeRegistrations==2 && state.retiringRegistrations==0,"concurrent registry remains intact");
        expect(remove(a.id)==0 && remove(b.id)==0,"remove concurrent observers");
    } else if (mode=="module-lifetime") {
        auto module=LoadLibraryExW((folder/L"OwnedHookCallbacks.dll").c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
        expect(module!=nullptr,"load owned callback module");
        auto reg=h::MakeUpdateRegistration(a.id,symbol<h::UpdatePre>(module,"OwnedPre"),symbol<h::UpdatePost>(module,"OwnedPost"),nullptr);
        expect(add(reg)==0,"register callback module");FreeLibrary(module);
        expect(GetModuleHandleW(L"OwnedHookCallbacks.dll")!=nullptr,"registry holds callback module references");
        Handles block;context.entered=block.entered;context.release=block.release;
        std::thread worker([&]{call(context);});block.wait();expect(remove(a.id)==ERROR_BUSY,"callback module remains leased in-flight");
        expect(GetModuleHandleW(L"OwnedHookCallbacks.dll")!=nullptr,"busy unregister must not unload callback module");
        SetEvent(block.release);worker.join();sequence({fixture::plugin_pre,fixture::backend_update,fixture::plugin_post});
        expect(remove(a.id)==0,"external final unregister releases module");
        expect(GetModuleHandleW(L"OwnedHookCallbacks.dll")==nullptr,"callback module unloads after final success");
    } else expect(false,"unknown fixture mode");
    expect(bad_error()==0,"backend always saw original incoming LastError and valid context");
    auto state=info(97);expect(state.activeRegistrations==0 && state.retiringRegistrations==0,"all registrations removed");
    std::puts("PASS owned hook fixture");return 0;
}
