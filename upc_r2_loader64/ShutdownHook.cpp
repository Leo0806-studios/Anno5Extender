#include "ShutdownHook.h"
#include "vendor/minhook/include/MinHook.h"
#include "vendor/minhook/src/hde/hde64.h"

#include <bcrypt.h>
#include <intrin.h>
#include <array>
#include <atomic>
#include <cstring>

#pragma comment(lib, "bcrypt.lib")

namespace Anno5Proxy::Shutdown {
namespace {
using Address = std::uintptr_t;
constexpr std::uint32_t MaximumBody = 4096, MaximumCaller = 64, MaximumUnwind = 128;
constexpr char SupportedImage[] = "e6c21fb8541a5e67128aa7c60f818fb09da31a46fda838fee2e2ff9947dc232b";
constexpr char NativeCode[] = "28498b7330498be3415e5f5dc3cccccc48895c2410488974242048894c24085557415441564157488bec4883ec20440fb6fa488b3d074a6201e8c265c6ff488b8f900100004885c9742a488b01ff90880000004885c0741c488b8f90010000488b01ff90880000004c8b0033d2488bc841ff5068488b8f080600004885c9740b488b01ba01000000ff50104533e44c89a708060000488b8f000600004885c9740b488b01418d542401ff50104c89a700060000488b0d964962014885c9740a488b01ba01000000ff10488b0db84962014885c9740a488b01ba01000000ff10488b0d8a4962014885c9740a488b01ba01000000ff10488b0d9c4962014885c9740e4438a1980000007405e861c01000488b9fa00500004885db7415488bcbe83ddcbbffba10030000488bcbe82422e100488b9f880500004885db7420488b4b084885c9740a488b01ba01000000ff10ba10000000488bcbe8f821e100488b9f900500004885db7415488bcbe8b06f0100ba40010000488bcbe8d721e100488b154c5e62014c896238488b8fc80400004885c97411488b01ba01000000ff10488b152b5e62014c89a7c8040000488b87c004000048894530488d4a20488d5530e89ca2b0ff488b8fc00400004885c9740b488b01ba01000000ff50304c89a7c0040000488bb710020000488975404885f60f8483000000488b5e304885db7416488bcbff15a0550001ba28000000488bcbe83f21e1004c8b76384d85f67441488b05bb5d6201488b9898020000498b0633d2498bceff104c897530488d8b98000000488b5108483b5110740a4c89324883410808eb0a4c8d4530e8d282aeff90488d4e0848894d30e8c4d20f00ba48000000488bcee8db20e1004c89a710020000488b9f4802000048895d304885db741948895d30488bcbe8b437b0ffba10000000488bcbe8ab20e1004c89a748020000488b4f084885c9740e488b01ba01000000ff104c896708488b4f104885c9740e488b01ba01000000ff104c896710488b4f184885c9740e488b01ba01000000ff104c896718488b4f204885c9740e488b01ba01000000ff104c896720488b8738020000488b18483bd8741f0f1f440000ba04000000488b4b10e82620e100488b1b483b9f3802000075e6488b8fd80000004885c9740e4883c120488b01ba01000000ff104c89a7d8000000488b8fa80100004885c974114c8925d2456201ba01000000e8dc1fe1004c89a7a8010000488b9f9805000048895d404885db0f848f000000488d052eb10f01488903488d4308488d0d08b10f01488908488b358e4662014c8b8618060000488b8e10060000493bc87424483901740b4883c108493bc875f2eb14488d51084c2bc2e89448e10048838618060000f848895d30488b4b184881c1182e0000488d5530e85fa0b0ff4c892528456201488d4b2848894d40e8cb2bb0ffba38000000488bcbe8321fe1004c89a798050000488b8f300100004885c97412488b01ba01000000ff50084c89a730010000488b0d0a4662014885c9740b488b01ba01000000ff50104c8925f3456201488bcfe8f3e30000488b0dacb36d014885c9740a488b01ba01000000ff104c892596b36d01c60597b36d0101488b8fe00400004885c9740e4883c120488b01ba01000000ff104c89a7e0040000488b8f080200004885c9740a488b01ba01000000ff10488b8fd00400004885c9740a488b01ba01000000ff104c89a7d0040000488b8fd80400004885c9740a488b01ba01000000ff104c89a7d8040000488b8fd00000004885c9740a488b01ba01000000ff104c89a7d0000000488b9fd802000048895d304885db7415488bcbe84985aeffba20000000488bcbe8101ee1004c89a7d8020000488b9ff801000048895d304885db74254c8d0deeedfbffba20000000448d42e5488bcbe83923e100baa8000000488bcbe8d41de1004c89a7f8010000488d0d1a444d01e83dfe6400488b87b80500004885c0743348894530e878dd6700488d4828488d5530e8ab9eb0ff488b8fb80500004885c9740a488b01ba01000000ff104c89a7b8050000488b8fa80500004885c97414488d0593521001488901ba08000000e8621de1004c89a7a8050000488b8fc80100004885c9740a488b01ba01000000ff104c89a7c80100004584ff0f8523010000488b0dba5962014885c97411488b01ba01000000ff104c8925a45962014c8925c5596201488b4f604885c9740a488b01ba01000000ff104c896760488b4f584885c9740a488b01ba01000000ff104c896758488b9fa001000048895d304885db7416488d4b08e88677aeffba20000000488bcbe8bd1ce1004c89a7a0010000488b9f9801000048895d304885db7420488d4b38e8c917b0ff90488d4b10e8bf17b0ffba70000000488bcbe8861ce1004c89a798010000488b8fc00500004885c97411488b01ba01000000ff104c89a7c0050000488b8fd80500004885c9740a488b01ba01000000ff104c89a7d8050000488b0db25862014885c97411488b01ba01000000ff104c89259c586201488b8ff80500004885c9740a488b01ba01000000ff10488b8f000700004885c97411488b01ba01000000ff104c89a700070000488b9fe806000048895d304885db742848895d30488b4b204885c97406e8d31be10090488bcbe8c674b0ffba30000000488bcbe8bd1be1004c89a7e8060000488b9ff806000048895d304885db7468488d736048897540488b4e204885c97406e8901be10090488bcee88374b0ff90488d733048897540488b4e204885c97406e8701be10090488bcee8f37ab4ff9048895d30488b4b204885c97406e8541be10090488bcbe84774b0ffba90000000488bcbe83e1be1004c89a7f8060000488b8f080800004885c97423488b01ff5058488b8f080800004885c9740a488b01ba01000000ff104c89a708080000488b8f100800004885c97411488b01ba01000000ff104c89a710080000488b5c2458488b7424684883c420415f415e415c5f5dc348895c241048896c2418488974242057";
constexpr char NativeCaller[] = "488b0d9db9a601448bb9f80400004183ff010f94c2e85a6f44004183ff037557c74424280a0000004c896424204c8d0db03c54014c8d05c93c5401488d15b63c";
constexpr char NativePdata[] = "e0ca570050d35700cc5b8a01";
constexpr char NativeUnwind[] = "111e0a001e640d001e340b001e3217f015e013c01170105003173901ec5b8a01";
constexpr unsigned char FirstInstruction[5] = {0x48,0x89,0x5c,0x24,0x10};

struct Profile {
    std::uint32_t target{}, body{}, normalReturn{}, caller{}, callerSize{}, pdata{}, unwind{}, unwindSize{};
    std::array<char,65> imageHash{};
    std::array<unsigned char,MaximumBody+32> code{};
    std::array<unsigned char,MaximumCaller> callerCode{};
    std::array<unsigned char,12> pdataCode{};
    std::array<unsigned char,MaximumUnwind> unwindCode{};
};
struct State {
    SRWLOCK control = SRWLOCK_INIT;
    Profile profile{};
    Address imageBase{};
    bool created{};
    std::atomic<Native> original{nullptr};
    std::atomic<Notification> notification{nullptr};
    std::atomic<Address> normalReturn{};
    std::atomic<bool> installed{false}, enabled{false}, claimed{false}, pinned{false};
    std::atomic<std::uint32_t> inFlight{0};
    std::atomic<DWORD> installStatus{ERROR_IO_PENDING}, notificationStatus{ERROR_IO_PENDING};
    std::atomic<std::uint64_t> entered{0}, normalCaller{0}, notifications{0}, completed{0}, rawReturn{0};
};
constinit State state{};
static_assert(sizeof(void*) == 8);
static_assert(std::atomic<Native>::is_always_lock_free);
static_assert(std::atomic<Notification>::is_always_lock_free);
static_assert(std::atomic<std::uint32_t>::is_always_lock_free);
static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
static_assert(std::atomic<bool>::is_always_lock_free);

struct PreserveError {
    DWORD error{GetLastError()};
    ~PreserveError() noexcept { SetLastError(error); }
};
struct ControlLock {
    bool acquired{TryAcquireSRWLockExclusive(&state.control) != FALSE};
    ~ControlLock() noexcept { if (acquired) ReleaseSRWLockExclusive(&state.control); }
};
void Increment(std::atomic<std::uint64_t>& value) noexcept {
    auto before=value.load(std::memory_order_relaxed);
    for (unsigned i=0; i!=4 && before<4096; ++i)
        if (value.compare_exchange_weak(before,before+1,std::memory_order_relaxed)) return;
}
bool Copy(Address source, void* output, std::size_t bytes) noexcept {
    SIZE_T read{};
    return source && ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(source),
        output,bytes,&read) && read==bytes;
}
int Hex(char value) noexcept {
    if (value>='0' && value<='9') return value-'0';
    if (value>='a' && value<='f') return value-'a'+10;
    if (value>='A' && value<='F') return value-'A'+10;
    return -1;
}
bool Decode(const char* text, unsigned char* output, std::size_t size) noexcept {
    for (std::size_t i=0;i!=size;++i) {
        const int high=Hex(text[2*i]), low=Hex(text[2*i+1]);
        if (high<0 || low<0) return false;
        output[i]=static_cast<unsigned char>((high<<4)|low);
    }
    return text[2*size]=='\0';
}
bool NativeProfile(Profile& profile) noexcept {
    profile.target=0x57cae0; profile.body=2160; profile.normalReturn=0x135b86;
    profile.caller=0x135b6c; profile.callerSize=64;
    profile.pdata=0x263a2ec; profile.unwind=0x18a5bcc; profile.unwindSize=32;
    std::memcpy(profile.imageHash.data(),SupportedImage,sizeof(SupportedImage));
    return Decode(NativeCode,profile.code.data(),profile.body+32) &&
        Decode(NativeCaller,profile.callerCode.data(),profile.callerSize) &&
        Decode(NativePdata,profile.pdataCode.data(),12) &&
        Decode(NativeUnwind,profile.unwindCode.data(),profile.unwindSize);
}

DWORD MainImageHash(std::array<char,65>& output) noexcept {
    wchar_t path[32768]{};
    const DWORD length=GetModuleFileNameW(nullptr,path,32768);
    if (!length) return GetLastError();
    if (length>=32768) return ERROR_INSUFFICIENT_BUFFER;
    HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,
        OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if (file==INVALID_HANDLE_VALUE) return GetLastError();
    DWORD result=ERROR_INVALID_DATA;
    BCRYPT_ALG_HANDLE algorithm{}; BCRYPT_HASH_HANDLE hash{};
    DWORD objectSize{},returned{}; PUCHAR object{};
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file,&size) || size.QuadPart<=0 || size.QuadPart>64*1024*1024) {
        CloseHandle(file); return ERROR_BAD_EXE_FORMAT;
    }
    if (BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,0)>=0 &&
        BCryptGetProperty(algorithm,BCRYPT_OBJECT_LENGTH,reinterpret_cast<PUCHAR>(&objectSize),
            sizeof(objectSize),&returned,0)>=0 && objectSize && objectSize<=1024*1024) {
        object=static_cast<PUCHAR>(HeapAlloc(GetProcessHeap(),0,objectSize));
        if (!object) result=ERROR_NOT_ENOUGH_MEMORY;
        else if (BCryptCreateHash(algorithm,&hash,object,objectSize,nullptr,0,0)>=0) {
            unsigned char buffer[32768]{}; bool good=true;
            for (;;) {
                DWORD bytes{};
                if (!ReadFile(file,buffer,sizeof(buffer),&bytes,nullptr)) {
                    result=GetLastError(); good=false; break;
                }
                if (!bytes) break;
                if (BCryptHashData(hash,buffer,bytes,0)<0) { good=false; break; }
            }
            unsigned char digest[32]{};
            if (good && BCryptFinishHash(hash,digest,sizeof(digest),0)>=0) {
                constexpr char digits[]="0123456789abcdef";
                for (unsigned i=0;i!=32;++i) {
                    output[2*i]=digits[digest[i]>>4]; output[2*i+1]=digits[digest[i]&15];
                }
                result=ERROR_SUCCESS;
            }
        }
    }
    if (hash) BCryptDestroyHash(hash);
    if (object) HeapFree(GetProcessHeap(),0,object);
    if (algorithm) BCryptCloseAlgorithmProvider(algorithm,0);
    CloseHandle(file);
    return result;
}

bool SameProfile(const Profile& a,const Profile& b) noexcept {
    return a.target==b.target && a.body==b.body && a.normalReturn==b.normalReturn &&
        a.caller==b.caller && a.callerSize==b.callerSize && a.pdata==b.pdata &&
        a.unwind==b.unwind && a.unwindSize==b.unwindSize &&
        a.imageHash==b.imageHash && a.code==b.code && a.callerCode==b.callerCode &&
        a.pdataCode==b.pdataCode && a.unwindCode==b.unwindCode;
}
bool Bounds(std::uint32_t rva,std::size_t bytes,std::uint32_t imageSize) noexcept {
    return rva<imageSize && bytes<=static_cast<std::size_t>(imageSize-rva);
}
bool ProfileShape(const Profile& p) noexcept {
    if (p.target<16 || p.body<5 || p.body>MaximumBody || p.callerSize<5 ||
        p.callerSize>MaximumCaller || p.unwindSize<4 || p.unwindSize>MaximumUnwind ||
        p.normalReturn<5 || p.normalReturn-5<p.caller) return false;
    const auto index=static_cast<std::uint64_t>(p.normalReturn)-5-p.caller;
    if (index+5>p.callerSize || p.callerCode[static_cast<std::size_t>(index)]!=0xe8) return false;
    std::int32_t displacement{};
    std::memcpy(&displacement,p.callerCode.data()+index+1,4);
    if (static_cast<std::int64_t>(p.normalReturn)+displacement!=p.target) return false;
    if (std::memcmp(p.code.data()+16,FirstInstruction,5)!=0) return false;
    hde64s instruction{};
    return hde64_disasm(p.code.data()+16,&instruction)==5 && !(instruction.flags&F_ERROR);
}

__declspec(noinline) std::uint64_t __fastcall Detour(std::uint64_t,std::uint64_t,
                                                    std::uint64_t,std::uint64_t);
bool CheckTrampoline(Address target,Native original) noexcept {
    std::array<unsigned char,19> trampoline{};
    if (!Copy(reinterpret_cast<Address>(original),trampoline.data(),trampoline.size()) ||
        std::memcmp(trampoline.data(),FirstInstruction,5)!=0 ||
        trampoline[5]!=0xff || trampoline[6]!=0x25 || trampoline[7] || trampoline[8] ||
        trampoline[9] || trampoline[10]) return false;
    Address destination{}; std::memcpy(&destination,trampoline.data()+11,sizeof(destination));
    return destination==target+5;
}
bool CheckOwnedEntry(Address target) noexcept {
    std::array<unsigned char,5> entry{};
    if (!Copy(target,entry.data(),entry.size()) || entry[0]!=0xe9) return false;
    std::int32_t displacement{}; std::memcpy(&displacement,entry.data()+1,4);
    const auto relay=static_cast<Address>(static_cast<std::int64_t>(target+5)+displacement);
    std::array<unsigned char,14> jump{};
    if (!Copy(relay,jump.data(),jump.size()) || jump[0]!=0xff || jump[1]!=0x25 ||
        jump[2] || jump[3] || jump[4] || jump[5]) return false;
    Address destination{}; std::memcpy(&destination,jump.data()+6,sizeof(destination));
    const auto original=state.original.load(std::memory_order_acquire);
    return destination==reinterpret_cast<Address>(&Detour) &&
        relay==reinterpret_cast<Address>(original)+19 && CheckTrampoline(target,original);
}

DWORD LiveGuards(const Profile& p,Address base,bool owned) noexcept {
    IMAGE_DOS_HEADER dos{}; IMAGE_NT_HEADERS64 nt{};
    if (!Copy(base,&dos,sizeof(dos)) || dos.e_magic!=IMAGE_DOS_SIGNATURE ||
        dos.e_lfanew<=0 || dos.e_lfanew>1024*1024 ||
        !Copy(base+static_cast<Address>(dos.e_lfanew),&nt,sizeof(nt)) ||
        nt.Signature!=IMAGE_NT_SIGNATURE || nt.FileHeader.Machine!=IMAGE_FILE_MACHINE_AMD64 ||
        nt.OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
        nt.FileHeader.SizeOfOptionalHeader!=sizeof(IMAGE_OPTIONAL_HEADER64) ||
        nt.OptionalHeader.NumberOfRvaAndSizes<=IMAGE_DIRECTORY_ENTRY_EXCEPTION) return ERROR_BAD_EXE_FORMAT;
    const auto imageSize=nt.OptionalHeader.SizeOfImage;
    const auto& exceptions=nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
    if (!Bounds(p.target-16,p.body+32,imageSize) || !Bounds(p.caller,p.callerSize,imageSize) ||
        !Bounds(p.unwind,p.unwindSize,imageSize) || !Bounds(p.pdata,12,imageSize) ||
        !Bounds(exceptions.VirtualAddress,exceptions.Size,imageSize) ||
        p.pdata<exceptions.VirtualAddress ||
        static_cast<std::uint64_t>(p.pdata)+12>static_cast<std::uint64_t>(exceptions.VirtualAddress)+exceptions.Size ||
        (p.pdata-exceptions.VirtualAddress)%12) return ERROR_BAD_EXE_FORMAT;
    RUNTIME_FUNCTION function{};
    std::memcpy(&function,p.pdataCode.data(),12);
    if (function.BeginAddress!=p.target || function.EndAddress!=p.target+p.body ||
        function.UnwindData!=p.unwind || (p.unwindCode[0]&7)!=1) return ERROR_REVISION_MISMATCH;
    const auto flags=p.unwindCode[0]>>3;
    const std::size_t minimum=((4+2*static_cast<std::size_t>(p.unwindCode[2])+3)&~std::size_t(3))+
        ((flags&4)?12:((flags&3)?4:0));
    if (minimum>p.unwindSize) return ERROR_REVISION_MISMATCH;
    std::array<unsigned char,MaximumBody+32> code{};
    std::array<unsigned char,MaximumCaller> caller{};
    std::array<unsigned char,MaximumUnwind> unwind{};
    std::array<unsigned char,12> pdata{};
    if (!Copy(base+p.target-16,code.data(),p.body+32) ||
        !Copy(base+p.caller,caller.data(),p.callerSize) ||
        !Copy(base+p.unwind,unwind.data(),p.unwindSize) ||
        !Copy(base+p.pdata,pdata.data(),12)) return ERROR_READ_FAULT;
    if (owned) {
        if (!CheckOwnedEntry(base+p.target)) return ERROR_REVISION_MISMATCH;
        std::memcpy(code.data()+16,p.code.data()+16,5);
    }
    if (std::memcmp(code.data(),p.code.data(),p.body+32) ||
        std::memcmp(caller.data(),p.callerCode.data(),p.callerSize) ||
        std::memcmp(unwind.data(),p.unwindCode.data(),p.unwindSize) ||
        std::memcmp(pdata.data(),p.pdataCode.data(),12)) return ERROR_REVISION_MISMATCH;
    return ERROR_SUCCESS;
}

bool Executable(Address address) noexcept {
    MEMORY_BASIC_INFORMATION page{};
    if (!VirtualQuery(reinterpret_cast<LPCVOID>(address),&page,sizeof(page)) ||
        page.State!=MEM_COMMIT || (page.Protect&(PAGE_GUARD|PAGE_NOACCESS))) return false;
    const DWORD access=page.Protect&0xff;
    return access==PAGE_EXECUTE || access==PAGE_EXECUTE_READ ||
        access==PAGE_EXECUTE_READWRITE || access==PAGE_EXECUTE_WRITECOPY;
}
bool PinAddress(Address address) noexcept {
    HMODULE module{};
    return GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
        reinterpret_cast<LPCWSTR>(address),&module)!=FALSE;
}
struct Flight {
    Flight() noexcept { state.inFlight.fetch_add(1); Increment(state.entered); }
    ~Flight() noexcept { PreserveError preserve; state.inFlight.fetch_sub(1); }
};
__declspec(noinline) std::uint64_t __fastcall Detour(std::uint64_t a,std::uint64_t b,
                                                    std::uint64_t c,std::uint64_t d) {
    const DWORD incoming=GetLastError();
    const Address caller=reinterpret_cast<Address>(_ReturnAddress());
    Flight flight;
    const auto original=state.original.load(std::memory_order_acquire);
    if (!original) __fastfail(FAST_FAIL_FATAL_APP_EXIT); // Unpublished-state invariant, never SDK fallback.
    if (caller==state.normalReturn.load(std::memory_order_relaxed)) {
        Increment(state.normalCaller);
        bool unclaimed=false;
        if (state.enabled.load() && state.claimed.compare_exchange_strong(unclaimed,true)) {
            const auto notification=state.notification.load(std::memory_order_acquire);
            if (notification) {
                Increment(state.notifications);
                state.notificationStatus.store(notification(),std::memory_order_relaxed);
            }
        }
    }
    SetLastError(incoming);
    const auto result=original(a,b,c,d);
    const DWORD outgoing=GetLastError();
    state.rawReturn.store(result,std::memory_order_relaxed);
    Increment(state.completed);
    SetLastError(outgoing);
    return result;
}

DWORD InstallProfile(Notification notification,const Profile& profile) noexcept {
    if (!notification || !ProfileShape(profile)) return ERROR_INVALID_PARAMETER;
    ControlLock lock;
    if (!lock.acquired) return ERROR_BUSY;
    // A failed revalidation must not leave prior notification admission armed.
    state.enabled.store(false);
    std::array<char,65> imageHash{};
    DWORD result=MainImageHash(imageHash);
    if (result) return result;
    if (imageHash!=profile.imageHash) return ERROR_REVISION_MISMATCH;
    const Address base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
    if (!base) return ERROR_INVALID_HANDLE;
    if (state.created && (state.imageBase!=base || !SameProfile(state.profile,profile) ||
        state.notification.load(std::memory_order_acquire)!=notification)) return ERROR_ALREADY_EXISTS;
    result=LiveGuards(profile,base,state.installed.load(std::memory_order_acquire));
    if (result) return result;
    if (state.installed.load(std::memory_order_acquire)) {
        state.enabled.store(true);
        return ERROR_SUCCESS; // Owned rearm; the once-only notification claim is not reset.
    }
    if (!Executable(reinterpret_cast<Address>(&Detour)) ||
        !Executable(reinterpret_cast<Address>(notification))) return ERROR_INVALID_ADDRESS;
    if (!PinAddress(reinterpret_cast<Address>(&Detour))) return ERROR_INVALID_HANDLE;
    state.pinned.store(true,std::memory_order_relaxed);
    if (!PinAddress(reinterpret_cast<Address>(notification))) return ERROR_INVALID_HANDLE;
    const auto initialize=MH_Initialize();
    if (initialize!=MH_OK && initialize!=MH_ERROR_ALREADY_INITIALIZED) return ERROR_INVALID_FUNCTION;
    if (!state.created) {
        void* original{};
        if (MH_CreateHook(reinterpret_cast<void*>(base+profile.target),
                reinterpret_cast<void*>(&Detour),&original)!=MH_OK) return ERROR_INVALID_FUNCTION;
        state.profile=profile; state.imageBase=base; state.created=true;
        state.notification.store(notification,std::memory_order_release);
        state.normalReturn.store(base+profile.normalReturn,std::memory_order_relaxed);
        // The detour acquires original before reading immutable metadata. Publish
        // it last, before enabling the patch, so the first call sees the gate.
        state.original.store(reinterpret_cast<Native>(original),std::memory_order_release);
    }
    if (!CheckTrampoline(base+profile.target,state.original.load(std::memory_order_acquire)))
        return ERROR_REVISION_MISMATCH;
    result=LiveGuards(profile,base,false);
    if (result) return result;
    state.enabled.store(true);
    const auto enable=MH_EnableHook(reinterpret_cast<void*>(base+profile.target));
    if (enable!=MH_OK) {
        state.enabled.store(false);
        return ERROR_INVALID_FUNCTION;
    }
    state.installed.store(true,std::memory_order_release);
    result=LiveGuards(profile,base,true);
    if (result) state.enabled.store(false);
    return result;
}

} // namespace

DWORD Install(Notification notification) noexcept {
    PreserveError preserve;
    Profile profile{};
    const DWORD result=NativeProfile(profile)?InstallProfile(notification,profile):ERROR_INVALID_DATA;
    state.installStatus.store(result,std::memory_order_relaxed);
    return result;
}
DWORD Close() noexcept {
    PreserveError preserve;
    ControlLock lock;
    if (!lock.acquired) return ERROR_BUSY;
    state.enabled.store(false);
    return state.inFlight.load()?ERROR_BUSY:ERROR_SUCCESS;
}
Status ReadStatus() noexcept {
    Status result;
    result.installed=state.installed.load(std::memory_order_acquire);
    result.enabled=state.enabled.load(); result.notificationClaimed=state.claimed.load();
    result.modulePinned=state.pinned.load(std::memory_order_relaxed);
    result.inFlight=state.inFlight.load();
    result.installStatus=state.installStatus.load(std::memory_order_relaxed);
    result.lastNotificationStatus=state.notificationStatus.load(std::memory_order_relaxed);
    result.entered=state.entered.load(std::memory_order_relaxed);
    result.normalCaller=state.normalCaller.load(std::memory_order_relaxed);
    result.notifications=state.notifications.load(std::memory_order_relaxed);
    result.completed=state.completed.load(std::memory_order_relaxed);
    result.rawReturn=state.rawReturn.load(std::memory_order_relaxed);
    return result;
}

#if defined(ANNO_PROXY_SHUTDOWN_FIXTURE)
DWORD InstallFixture(Notification notification,const FixtureProfile& input) noexcept {
    PreserveError preserve;
    Profile p{};
    if (input.size!=sizeof(input) || input.bodySize<5 || input.bodySize>MaximumBody ||
        input.callerWindowSize<5 || input.callerWindowSize>MaximumCaller ||
        input.unwindSize<4 || input.unwindSize>MaximumUnwind) return ERROR_INVALID_PARAMETER;
    p.target=input.targetRva; p.body=input.bodySize; p.normalReturn=input.normalReturnRva;
    p.caller=input.callerWindowRva; p.callerSize=input.callerWindowSize;
    p.pdata=input.pdataRva; p.unwind=input.unwindRva; p.unwindSize=input.unwindSize;
    if (!Copy(reinterpret_cast<Address>(input.imageSha256),p.imageHash.data(),65) ||
        !Copy(reinterpret_cast<Address>(input.codeWithAdjacent),p.code.data(),p.body+32) ||
        !Copy(reinterpret_cast<Address>(input.callerWindow),p.callerCode.data(),p.callerSize) ||
        !Copy(reinterpret_cast<Address>(input.pdataBytes),p.pdataCode.data(),12) ||
        !Copy(reinterpret_cast<Address>(input.unwindBytes),p.unwindCode.data(),p.unwindSize)) return ERROR_READ_FAULT;
    if (p.imageHash[64]) return ERROR_INVALID_PARAMETER;
    for (unsigned i=0;i!=64;++i) {
        const int value=Hex(p.imageHash[i]);
        if (value<0) return ERROR_INVALID_PARAMETER;
        p.imageHash[i]="0123456789abcdef"[value];
    }
    const DWORD result=InstallProfile(notification,p);
    state.installStatus.store(result,std::memory_order_relaxed);
    return result;
}
#endif

} // namespace Anno5Proxy::Shutdown
