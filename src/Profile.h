#pragma once
#include <algorithm>
#include <vector>
bool read(uintptr_t address,void* output,size_t length) {
    SIZE_T copied=0;
    return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(address),output,length,&copied) && copied==length;
}
template<class T> bool read(uintptr_t address,T& output) { return read(address,&output,sizeof(output)); }
struct NativeSite { uint32_t rva; size_t size; uint8_t bytes[6]; };
constexpr NativeSite nativeSites[]={
{0x24B9E6,5,{0x68,0x14,0x13,0x00,0x00}},
{0x24BA10,6,{0xC7,0x00,0x14,0x00,0x00,0x00}},
{0x24BA16,5,{0xBE,0x14,0x00,0x00,0x00}},
{0x24BB37,5,{0xB9,0xC4,0x04,0x00,0x00}},
{0x248ADC,6,{0x81,0xC2,0x10,0x13,0x00,0x00}},
{0x24A134,6,{0x8D,0xB1,0x10,0x13,0x00,0x00}},
{0x24A243,6,{0x81,0xC2,0x10,0x13,0x00,0x00}},
{0x24A2A2,6,{0x81,0xC7,0x10,0x13,0x00,0x00}},
{0x24A2D2,6,{0x8D,0xA9,0x10,0x13,0x00,0x00}},
{0x24A34D,6,{0x81,0xC2,0x10,0x13,0x00,0x00}},
{0x24A39A,6,{0x8D,0xB0,0x10,0x13,0x00,0x00}},
{0x24A77B,6,{0x81,0xC1,0x10,0x13,0x00,0x00}},
{0x24A7AD,6,{0x81,0xC2,0x10,0x13,0x00,0x00}},
{0x24ADCC,6,{0x81,0xC2,0x10,0x13,0x00,0x00}},
{0x24AE56,5,{0x05,0x10,0x13,0x00,0x00}},
{0x24AF0A,6,{0x81,0xC2,0x10,0x13,0x00,0x00}},
{0x24AF7F,6,{0x81,0xC2,0x10,0x13,0x00,0x00}},
{0x24BF02,6,{0x8D,0x82,0x10,0x13,0x00,0x00}},
{0x2461C7,6,{0x8D,0xBA,0x10,0x13,0x00,0x00}},
{0x246200,6,{0x8D,0xBA,0x10,0x13,0x00,0x00}},
{0x246229,6,{0x8D,0xBA,0x10,0x13,0x00,0x00}},
{0x24625D,6,{0x8D,0xBA,0x10,0x13,0x00,0x00}},
{0x246290,6,{0x8D,0xBA,0x10,0x13,0x00,0x00}},
{0x2462BD,6,{0x8D,0xBA,0x10,0x13,0x00,0x00}},
{0x2462D6,6,{0x81,0xC2,0x10,0x13,0x00,0x00}},
{0x24A41E,6,{0x8D,0xB1,0x10,0x13,0x00,0x00}},
{0x24A44E,6,{0x8D,0xB1,0x10,0x13,0x00,0x00}},
{0x24AC93,6,{0x81,0xC2,0x10,0x13,0x00,0x00}},
{0x24AD0B,5,{0x05,0x10,0x13,0x00,0x00}},
{0x249DE6,6,{0x8D,0xB9,0x10,0x13,0x00,0x00}},
};

struct AudioSites {
    uint32_t request{}, volume{}, ui{}, spatialCall{}, secondaryCall{}, updateCall{}, soundEnabled{}, pool{}, timedRamp{};
    std::array<uint32_t,14> uiCalls{};
};
struct AudioChecks {
    unsigned timedRamps{}, poolLayouts{}, spatial{}, secondary{}, updates{};
    bool livePool{};
};
AudioSites audioSites{};
constexpr uint8_t continuation[]={0x89,0x86,0xe0,1,0,0,0xc7,0x86,0xe4,1,0,0,0,0,0x40,0x40,0x5f,0x5e,0x5b,0xc2,8,0};
constexpr uint8_t uiPrefix[]={0x83,0xec,0x10,0x0f,0xbf,0x44,0x24,0x14};
constexpr uint8_t volumePrefix[]={0x8b,0x54,0x24,4,0x85,0xd2,0x7c,0x2e};

// Timed, handle-selected ramp. EDI is the selector and ECX the matched slot.
constexpr uint8_t rampSelector[]={0x3b,0xfb,0x7c,0x08,0x39,0xb9,0xc0,0,0,0,0x75,0x4b,0x3b,0xf3,0x74,0x1d,0xa1};
constexpr uint8_t rampCalculation[]={0x8b,0x51,0x70,0xc1,0xe0,0x0c,0x2b,0xc2,0x89,0x71,0x6c,0x05,0,8,0,0,0x99,0xf7,0xfe,0x89,0x41,0x74};

bool validate(uintptr_t base,uintptr_t& pool) {
    AudioChecks checks{};
    pool=0;
    IMAGE_DOS_HEADER dos{}; IMAGE_NT_HEADERS32 nt{};
    if(!base || !read(base,dos) || dos.e_magic!=IMAGE_DOS_SIGNATURE || dos.e_lfanew<=0 || dos.e_lfanew>=0x1000 ||
        !read(base+dos.e_lfanew,nt) || nt.Signature!=IMAGE_NT_SIGNATURE || nt.FileHeader.Machine!=IMAGE_FILE_MACHINE_I386 ||
        nt.OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR32_MAGIC || nt.FileHeader.SizeOfOptionalHeader!=sizeof(IMAGE_OPTIONAL_HEADER32) ||
        nt.FileHeader.NumberOfSections>96 || nt.OptionalHeader.SizeOfImage>UINTPTR_MAX-base) return false;
    const auto fingerprint=nt.FileHeader.TimeDateStamp;
    const auto size=nt.OptionalHeader.SizeOfImage;
    if(!((fingerprint==0x6ac37846 && size==0xc15000) || (fingerprint==0x6ae818b4 && size==0xc17000) ||
         (fingerprint==0x69144fb9 && size==0xbdf000))) return false;
    std::vector<IMAGE_SECTION_HEADER> sections(nt.FileHeader.NumberOfSections);
    if(!read(base+dos.e_lfanew+sizeof nt,sections.data(),sections.size()*sizeof(IMAGE_SECTION_HEADER))) return false;
    IMAGE_SECTION_HEADER text{};
    unsigned texts=0;
    for(const auto& s:sections) {
        if(s.VirtualAddress>size || s.Misc.VirtualSize>size-s.VirtualAddress) return false;
        if(!std::memcmp(s.Name,".text\0\0\0",8) && (s.Characteristics&IMAGE_SCN_MEM_EXECUTE)) {text=s; ++texts;}
    }
    if(texts!=1 || !text.Misc.VirtualSize || text.Misc.VirtualSize>0x4000000) return false;
    std::vector<uint8_t> code(text.Misc.VirtualSize);
    if(!read(base+text.VirtualAddress,code.data(),code.size())) return false;
    auto contains=[&](int64_t pos,size_t len) {return pos>=0 && uint64_t(pos)+len<=code.size();};
    auto bytes=[&](int64_t pos,const uint8_t* pattern,size_t len) {
        return contains(pos,len) && !std::memcmp(code.data()+pos,pattern,len);
    };
    auto is=[&](int64_t pos,std::initializer_list<uint8_t> pattern) {return bytes(pos,pattern.begin(),pattern.size());};
    auto word=[&](int64_t pos) {uint32_t n; std::memcpy(&n,code.data()+pos,4);return n;};
    auto destination=[&](int64_t pos)->int64_t {
        if(!contains(pos,5) || code[static_cast<size_t>(pos)]!=0xe8) return -1;
        return pos+5+static_cast<int32_t>(word(pos+1));
    };
    auto writable=[&](uint32_t address,size_t n) {
        if(address<base) return false;
        const auto rva=address-base;
        for(const auto& s:sections) if((s.Characteristics&IMAGE_SCN_MEM_WRITE) && !(s.Characteristics&IMAGE_SCN_MEM_EXECUTE) &&
            rva>=s.VirtualAddress && uint64_t(rva-s.VirtualAddress)+n<=s.Misc.VirtualSize) return true;
        return false;
    };
    AudioSites result{};
    auto rva=[&](int64_t pos){return static_cast<uint32_t>(pos)+text.VirtualAddress;};
    constexpr char ids[][5]={"0001","0002","0003","0004","0006","0005","0009","0010","0011","0013","0014","0015","0016","0039"};
    std::array<unsigned,14> idCounts{};
    uint32_t uiRequest=0, secondaryRequest=0;
    bool sameUi=true;
    for(int64_t p=0;p<static_cast<int64_t>(code.size());++p) {
        if(code[static_cast<size_t>(p)]==0x68 && is(p,{0x68,0x14,0x13,0,0})) {
            bool policy=true;
            for(const auto& site:nativeSites)
                if(!bytes(p+int64_t(site.rva)-nativeSites[0].rva,site.bytes,site.size)){policy=false;break;}
            if(policy && is(p+0x4b,{0x89,0x3d}) && is(p+0x51,{0xeb,6,0x89,0x2d}) && contains(p+0x55,4)) {
                auto address=word(p+0x4d);
                if(address==word(p+0x55) && writable(address,4)) {++checks.poolLayouts;result.pool=address-base;}
            }
        }
        if(code[static_cast<size_t>(p)]==0x8b && bytes(p,rampCalculation,sizeof rampCalculation) &&
            bytes(p-21,rampSelector,sizeof rampSelector) && writable(word(p-4),4)) {
            ++checks.timedRamps;
            result.timedRamp=rva(p);
        }
        if(code[static_cast<size_t>(p)]!=0xe8) continue;
        const auto to=destination(p);
        if(!contains(to,8)) continue;
        if(bytes(p+5,continuation,sizeof continuation) && is(p-2,{0x50,0x52}) && code[static_cast<size_t>(to)]==0xa0 &&
           is(to+5,{0x56,0x84,0xc0,0x8b,0xf1,0x74,0x3a}) && writable(word(to+1),1)) {
            ++checks.spatial;result.request=rva(to);result.spatialCall=rva(p);result.soundEnabled=word(to+1)-base;
        }
        if(is(p-8,{0x8d,0x4c,0x24,4,0x50,0x51,0x8b,0xce}) && is(p+5,{0x5e,0x83,0xc4,0x10,0xc2,0x18,0})) {
            ++checks.secondary;result.secondaryCall=rva(p);secondaryRequest=rva(to);
        }
        if(is(p-10,{0x8b,0x96,0xe0,1,0,0,0x6a,0,0x50,0x52}) && is(p+5,{0x83,0xc4,0x0c,0x32,0xc0,0x5e,0x83,0xc4,0x20,0xc3}) &&
            bytes(to,volumePrefix,sizeof volumePrefix)) {++checks.updates;result.volume=rva(to);result.updateCall=rva(p);}
        if(!is(p-5,{0x50,0x6a,0x40,0x8b,0xce}) || !is(p+5,{0x5e,0x59,0xc3}) ||
            !is(p-66,{0x68}) || !bytes(to,uiPrefix,sizeof uiPrefix)) continue;
        for(size_t id=0;id<idCounts.size();++id) {
            if(!bytes(p-65,reinterpret_cast<const uint8_t*>(ids[id]),4)) continue;
            const auto nested=destination(to+0x36);
            if(!contains(nested,8) || !is(to+0x3b,{0x83,0xc4,0x10,0xc2,8,0})) continue;
            if(result.ui && result.ui!=rva(to)) sameUi=false;
            result.ui=rva(to);uiRequest=rva(nested);result.uiCalls[id]=rva(p);++idCounts[id];
        }
    }
    uint32_t count=0;
    checks.livePool=checks.poolLayouts==1 && read(base+result.pool,pool) && pool>=0x10000 && read(pool-4,count) && count==20;
    if(!checks.livePool || checks.timedRamps!=1 || checks.spatial!=1 || checks.secondary!=1 || checks.updates!=1 || !sameUi ||
        secondaryRequest!=result.request || uiRequest!=result.request ||
        !std::all_of(idCounts.begin(),idCounts.end(),[](unsigned n){return n==1;})) return false;
    audioSites=result;
    return true;
}
