#ifdef NDEBUG
#undef NDEBUG // This executable uses assertions as test checks, including in release builds.
#endif
#include <fstream>
#include "../src/VanaSound.cpp"
#include <cassert>
#include <vector>

int recordedVolume=0,recordedDuration=0,recordedToken=0;
void put32(uint8_t* p,uint32_t value) { std::memcpy(p,&value,4); }
void call_at(uint8_t* code,size_t site,size_t target) {
    code[site]=0xE8; put32(code+site+1,static_cast<uint32_t>(target-site-5));
}
struct Running {
    RequestFn request; void* object; volatile LONG stop=0,calls=0,failures=0;
    static DWORD WINAPI run(void* p) {
        auto& r=*static_cast<Running*>(p);
        while(!InterlockedCompareExchange(&r.stop,0,0)) {
            if(r.request(r.object,nullptr,100)!=123) InterlockedIncrement(&r.failures);
            InterlockedIncrement(&r.calls); Sleep(0);
        } return 0;
    }
};
// Offline image fixtures contain native code and operands but no active sound pool.
int mapped_layout(const char* file) {
    std::ifstream input(file,std::ios::binary);
    std::vector<uint8_t> sample{std::istreambuf_iterator<char>(input),{}};
    assert(sample.size()>0x1000);
    auto dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(sample.data());
    assert(dos->e_magic==IMAGE_DOS_SIGNATURE && dos->e_lfanew>0 && dos->e_lfanew<0x800);
    auto nt=reinterpret_cast<const IMAGE_NT_HEADERS32*>(sample.data()+dos->e_lfanew);
    const bool phoenix=nt->FileHeader.TimeDateStamp==0x6ac37846;
    assert(phoenix || nt->FileHeader.TimeDateStamp==0x6ae818b4);
    auto base=nt->OptionalHeader.ImageBase;
    auto image=static_cast<uint8_t*>(VirtualAlloc(reinterpret_cast<void*>(base),nt->OptionalHeader.SizeOfImage,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
    assert(image && sample.size()<=nt->OptionalHeader.SizeOfImage);
    std::memcpy(image,sample.data(),sample.size());
    const uint32_t poolField=phoenix?0x6690c8:0x66a280;
    put32(image+poolField,base+0x700004);put32(image+0x700000,20);
    uintptr_t pool=0;
    bool ok=validate(base,pool);
    assert(ok && audioSites.pool==poolField && audioSites.soundEnabled==(phoenix?0x4638f5u:0x464aa5u));
    assert(audioSites.request==0x36f50 && audioSites.ui==0x36f00 && audioSites.volume==0x38470);
    for(size_t id=0;id<14;++id) assert(audioSites.uiCalls[id]==0x37b82+96*id);
    assert(VirtualFree(image,0,MEM_RELEASE));
    return 0;
}
void test_zone_inventory(const std::filesystem::path& path) {
    assert(!scenery::load(path.string().c_str()));
    std::ofstream dat(path,std::ios::binary);
    auto section=[&](const char* tag,unsigned kind,unsigned id=0) {
        const uint32_t meta=((id ? 2u : 1u)<<7)|kind;
        const char padding[8]{};
        dat.write(tag,4).write(reinterpret_cast<const char*>(&meta),4).write(padding,8);
        if(id) dat.write("SeSep\0\0\0",8).write(reinterpret_cast<const char*>(&id),4).write(padding,4);
    };
    auto load=[&]{ return scenery::load(path.string().c_str()); };
    section("zone",1);
    uint32_t id=7000;
    for(auto folder:{"door","lift","xdoo","effe","mode","weat","@123"}) {
        section(folder,1); section("snd0",61,id++); section("end ",0);
    }
    section("even",1); section("_456",1); section("snd0",61,id++); section("end ",0); section("end ",0);
    section("misc",1); section("snd0",61,8101); section("end ",0); section("end ",0);
    dat.close();
    auto ids=load();
    assert(ids && *ids==scenery::Ids({7000,7001,7002,7003,7004,7005,7006,7007}));
    const auto size=std::filesystem::file_size(path);
    for(auto cut:{1u,16u,32u}) {
        std::filesystem::resize_file(path,size-cut);
        assert(!load());
    }
    dat.open(path,std::ios::binary|std::ios::trunc);
    section("zone",1); section("lift",1); section("snd0",61); section("end ",0); section("end ",0);
    dat.close(); assert(!load());
    dat.open(path,std::ios::binary|std::ios::trunc);
    section("zone",1); section("end ",0); dat.close();
    ids=load(); assert(ids && ids->empty());
    assert(std::filesystem::remove(path));
}
// Run the fixture's native interpolation through the installed bridge with
// the same registers as the client. Include a nonzero starting level so a
// second application of gain to the whole step would be observable.
int scheduled_step(void* calculation,int token) {
    int slot[30]{};
    slot[0x70/4]=700*4096;
    __asm {
        mov edi,token
        lea ecx,slot
        mov esi,25
        mov eax,2340
        call calculation
    }
    assert(slot[0x6c/4]==25);
    return slot[0x74/4];
}
int main(int argc,char** argv) {
    if(argc==3 && !std::strcmp(argv[1],"--mapped")) return mapped_layout(argv[2]);
    assert(argc==3 || argc==4); module=GetModuleHandleW(nullptr);
    LONG value=0;
    auto settings=std::filesystem::path(argv[1]).parent_path()/(L"settings-test-"+std::to_wstring(GetCurrentProcessId())+L".cfg");
    test_zone_inventory(settings.string()+".dat");
    DeleteFileW(settings.c_str());
    assert(load_gain(settings,value)==SettingResult::Missing && value==100);
    for(LONG expected:{0,20,50,100}) {
        assert(save_gain(settings,expected)==0);
        value=-1; assert(load_gain(settings,value)==SettingResult::Loaded && value==expected);
    }
    assert(save_gain(settings,101)==ERROR_INVALID_PARAMETER);
    assert(load_gain(settings,value)==SettingResult::Loaded && value==100);
    HANDLE held=CreateFileW(settings.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr); assert(held!=INVALID_HANDLE_VALUE);
    assert(save_gain(settings,20)!=0); CloseHandle(held);
    assert(load_gain(settings,value)==SettingResult::Loaded && value==100);
    for(auto bad:{"volume=101", "volume=-1", "volume=50junk", "volume=", "other=50", "volume=20\nextra"}) {
        FILE* file=nullptr; assert(!_wfopen_s(&file,settings.c_str(),L"wb")); std::fputs(bad,file); std::fclose(file);
        assert(load_gain(settings,value)==SettingResult::Invalid && value==100);
    }
    assert(DeleteFileW(settings.c_str()));
    assert(parse_gain("0",value)&&value==0); assert(parse_gain("100",value)&&value==100);
    for(auto text:{"", "101", "-1", "50x", "50 ", "99999999"}) assert(!parse_gain(text,value));
    assert(scaled(-1,100)==-1 && scaled(150,100)==150 && scaled(127,50)==64 && scaled(127,0)==0);
    struct Reference {uint32_t timestamp,size,soundEnabled,pool,policyDelta;};
    constexpr Reference reference[]={{0x6ac37846,0xc15000,0x4638f5,0x6690c8,0},{0x6ae818b4,0xc17000,0x464aa5,0x66a280,0x1610}};
    const auto& selected=reference[std::atoi(argv[2])];
    auto image=static_cast<uint8_t*>(VirtualAlloc(nullptr,selected.size,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE)); assert(image);
    clientBase=reinterpret_cast<uintptr_t>(image);
    auto dos=reinterpret_cast<IMAGE_DOS_HEADER*>(image); dos->e_magic=IMAGE_DOS_SIGNATURE; dos->e_lfanew=0x100;
    auto nt=reinterpret_cast<IMAGE_NT_HEADERS32*>(image+0x100);
    nt->Signature=IMAGE_NT_SIGNATURE; nt->FileHeader.Machine=IMAGE_FILE_MACHINE_I386;
    nt->FileHeader.TimeDateStamp=selected.timestamp; nt->OptionalHeader.SizeOfImage=selected.size;
    nt->FileHeader.SizeOfOptionalHeader=sizeof(IMAGE_OPTIONAL_HEADER32);nt->OptionalHeader.Magic=IMAGE_NT_OPTIONAL_HDR32_MAGIC;
    nt->FileHeader.NumberOfSections=2;
    auto sec=IMAGE_FIRST_SECTION(nt);
    std::memcpy(sec->Name,".text",5);sec->Characteristics=IMAGE_SCN_MEM_EXECUTE;sec->VirtualAddress=0x1000;sec->Misc.VirtualSize=0x330000;
    ++sec;sec->Characteristics=IMAGE_SCN_MEM_WRITE;sec->VirtualAddress=0x340000;sec->Misc.VirtualSize=selected.size-0x340000;
    for(const auto& site:nativeSites) std::memcpy(image+site.rva+selected.policyDelta,site.bytes,site.size);
    auto put=[&](size_t at,std::initializer_list<uint8_t> data){std::copy(data.begin(),data.end(),image+at);};
    auto alloc=0x24b9e6+selected.policyDelta;
    put(alloc+0x4b,{0x89,0x3d});put(alloc+0x51,{0xeb,6,0x89,0x2d});
    put32(image+alloc+0x4d,clientBase+selected.pool);put32(image+alloc+0x55,clientBase+selected.pool);
    put32(image+selected.pool,clientBase+0x700004);put32(image+0x700000,20);
    put(0x363fd,{0x50,0x52});call_at(image,0x363ff,0x36f50);
    std::memcpy(image+0x36404,continuation,sizeof continuation);
    put(0x36f50,{0xa0});put32(image+0x36f51,clientBase+selected.soundEnabled);put(0x36f55,{0x56,0x84,0xc0,0x8b,0xf1,0x74,0x3a});
    put(0x3700c,{0x8d,0x4c,0x24,4,0x50,0x51,0x8b,0xce});call_at(image,0x37014,0x36f50);put(0x37019,{0x5e,0x83,0xc4,0x10,0xc2,0x18,0});
    put(0x36706,{0x8b,0x96,0xe0,1,0,0,0x6a,0,0x50,0x52});call_at(image,0x36710,0x38470);put(0x36715,{0x83,0xc4,0xc,0x32,0xc0,0x5e,0x83,0xc4,0x20,0xc3});
    std::memcpy(image+0x38470,volumePrefix,8);std::memcpy(image+0x36f00,uiPrefix,8);call_at(image,0x36f36,0x36f50);put(0x36f3b,{0x83,0xc4,0x10,0xc2,8,0});
    const char ids[][5]={"0001","0002","0003","0004","0006","0005","0009","0010","0011","0013","0014","0015","0016","0039"};
    for (unsigned i=0;i<14;++i) {
        auto site=0x37b82+i*96;image[site-66]=0x68;std::memcpy(image+site-65,ids[i],4);
        put(site-5,{0x50,0x6a,0x40,0x8b,0xce});call_at(image,site,0x36f00);put(site+5,{0x5e,0x59,0xc3});
    }
    constexpr size_t rampSite=0x31000;
    std::memcpy(image+rampSite-21,rampSelector,sizeof rampSelector);
    put32(image+rampSite-4,clientBase+selected.soundEnabled);
    std::memcpy(image+rampSite,rampCalculation,sizeof rampCalculation);
    uintptr_t pool=0;
    assert(validate(clientBase,pool) && pool==clientBase+0x700004);
    assert(audioSites.spatialCall==0x363ff && audioSites.secondaryCall==0x37014 && audioSites.updateCall==0x36710);
    assert(audioSites.timedRamp==rampSite);
    image[rampSite-21]^=1; assert(!validate(clientBase,pool)); image[rampSite-21]^=1;
    put32(image+0x700000,32);assert(!validate(clientBase,pool));put32(image+0x700000,20);
    for(const auto& site:nativeSites) {
        image[site.rva+selected.policyDelta]^=1;assert(!validate(clientBase,pool));image[site.rva+selected.policyDelta]^=1;
    }
    image[0x36404]^=1;assert(!validate(clientBase,pool));image[0x36404]^=1;
    nt->FileHeader.TimeDateStamp^=1;assert(!validate(clientBase,pool));nt->FileHeader.TimeDateStamp^=1;
    // A duplicate UI sound ID must fail even when the raw total remains fourteen.
    std::memcpy(image+0x37be2-65,"0001",4);assert(!validate(clientBase,pool));
    std::memcpy(image+0x37be2-65,"0002",4);
    assert(validate(clientBase,pool));
    // Move mixer code independently of the allocator and keep all data addresses fixed.
    constexpr size_t mixerStart=0x36000, mixerSize=0x3000, relocated=0x46000;
    std::memcpy(image+relocated,image+mixerStart,mixerSize);
    assert(!validate(clientBase,pool)); // both copies have valid internal calls
    std::memset(image+mixerStart,0,mixerSize);
    assert(validate(clientBase,pool));
    assert(audioSites.request==0x46f50 && audioSites.volume==0x48470 && audioSites.spatialCall==0x463ff);
    std::memcpy(image+mixerStart,image+relocated,mixerSize);
    std::memset(image+relocated,0,mixerSize);
    assert(validate(clientBase,pool));
    const uint8_t request[]={0xA0,0,0,0,0,0x56,0x84,0xC0,
        0x8B,0x44,0x24,8,0x89,0x41,8,0x8B,0x44,0x24,12,0x89,0x41,12,
        0x8B,0x01,0x5E,0xC2,8,0};
    std::memcpy(image+0x36F50,request,sizeof(request)); put32(image+0x36F51,static_cast<uint32_t>(clientBase+audioSites.soundEnabled));
    std::memcpy(image+0x38470,volumePrefix,8);
    auto cursor=image+0x38478;
    for(auto entry:{std::pair<int,int*>{8,&recordedVolume},{12,&recordedDuration},{4,&recordedToken}}) {
        const uint8_t op[]={0x8B,0x44,0x24,static_cast<uint8_t>(entry.first),0xA3,0,0,0,0};
        std::memcpy(cursor,op,sizeof(op)); put32(cursor+5,reinterpret_cast<uintptr_t>(entry.second)); cursor+=sizeof(op);
    }
    *cursor=0xC3; image[0x384A6]=0xC3;
    for(auto site:{0x363FF,0x37014,0x38208}) {
        const uint8_t pushes[]={0xFF,0x74,0x24,8,0xFF,0x74,0x24,8};
        std::memcpy(image+site-8,pushes,8); call_at(image,site,0x36F50);
        const uint8_t end[]={0xC2,8,0}; std::memcpy(image+site+5,end,3);
    }
    // UI conversion wrapper nests into the same request detour: no double gain.
    std::memcpy(image+0x36F00,uiPrefix,8);
    std::memset(image+0x36F08,0x90,0x36F36-0x36F08);
    const uint8_t uiArgs[]={0x83,0xC4,0x10,0xFF,0x74,0x24,8,0xFF,0x74,0x24,8};
    std::memcpy(image+0x36F08,uiArgs,sizeof(uiArgs)); call_at(image,0x36F36,0x36F50);
    const uint8_t uiEnd[]={0xC2,8,0}; std::memcpy(image+0x36F3B,uiEnd,3);
    for(auto site:audioSites.uiCalls) {
        const uint8_t args[]={0xFF,0x74,0x24,8,0xFF,0x74,0x24,8};
        std::memcpy(image+site-8,args,8); call_at(image,site,0x36F00); std::memcpy(image+site+5,uiEnd,3);
    }
    const uint8_t unknownUiArgs[]={0xFF,0x74,0x24,8,0xFF,0x74,0x24,8};
    std::memcpy(image+0x38230,unknownUiArgs,8); call_at(image,0x38238,0x36F00); std::memcpy(image+0x3823D,uiEnd,3);
    for(auto site:{0x36710,0x3810C}) {
        const uint8_t push[]={0xFF,0x74,0x24,12};
        for(int i=0;i<3;++i) std::memcpy(image+site-12+i*4,push,4);
        call_at(image,site,0x38470); const uint8_t end[]={0x83,0xC4,12,0xC3}; std::memcpy(image+site+5,end,4);
    }
    image[0x363FF]=0x90; assert(enable_hooks()==MH_ERROR_UNSUPPORTED_FUNCTION && !hooksCreated); image[0x363FF]=0xE8;
    image[rampSite+sizeof rampCalculation]=0xc3;
    DWORD previous=0; assert(VirtualProtect(image,0x40000,PAGE_EXECUTE_READ,&previous));
    assert(FlushInstructionCache(GetCurrentProcess(),image,0x40000));
    auto element=reinterpret_cast<RequestFn>(image+0x363F7),spatial=reinterpret_cast<RequestFn>(image+0x3700C),other=reinterpret_cast<RequestFn>(image+0x38200);
    auto update=reinterpret_cast<VolumeFn>(image+0x36704),otherUpdate=reinterpret_cast<VolumeFn>(image+0x38100);
    uint32_t resource[15]={123,0,0,0}; std::memcpy(&resource[12],"SeSep",5); resource[14]=128001; uint32_t pan=64;
    assert(enable_hooks()==MH_OK);
    scenery::current.store(std::make_shared<scenery::Ids>(scenery::Ids{2009,8008,8082,9007}));
    // Installed detours must pass through untouched while installation is incomplete.
    mixerActive.store(false);
    InterlockedExchange(&gainPercent,0);
    resource[0]=0xffffffff;
    assert(element(resource,&pan,127)==-1 && resource[3]==127);
    resource[0]=123;
    mixerActive.store(true);
    InterlockedExchange(&gainPercent,100);
    assert(element(resource,&pan,127)==123 && resource[3]==127);
    for(LONG p:{0,25,50,100}) {
        InterlockedExchange(&gainPercent,p);
        assert(scheduled_step(image+rampSite,123)==((2340*p/100-700)*4096+2048)/25);
        for(int unknown:{-1,0,124,2171}) assert(scheduled_step(image+rampSite,unknown)==((2340-700)*4096+2048)/25);
    }
    InterlockedExchange(&gainPercent,0);
    update(123,80,17); assert(recordedVolume==0);
    scenery::current.store(nullptr);
    assert(element(resource,&pan,127)==123 && resource[3]==127);
    update(123,80,17); assert(recordedVolume==80 && action_ramp_level(123,2340)==2340);
    scenery::current.store(std::make_shared<scenery::Ids>(scenery::Ids{2009,8008,8082,9007}));
    for(LONG percent:{100,50,0,100}) {
        InterlockedExchange(&gainPercent,percent);
        for(auto requestFn:{element,spatial}) {
            SetLastError(4321); assert(requestFn(resource,&pan,127)==123); assert(GetLastError()==4321);
            assert(resource[2]==reinterpret_cast<uintptr_t>(&pan) && resource[3]==static_cast<uint32_t>(scaled(127,percent)));
            resource[0]=0xFFFFFFFF; assert(requestFn(resource,&pan,90)==(requestFn==element?0:-1));
            resource[0]=0; assert(requestFn(resource,&pan,90)==0);
            resource[0]=0xFFFFFFFE; assert(requestFn(resource,&pan,90)==-2); resource[0]=123;
        }
        for(auto id:{2009u,2184u,2250u,8008u,8082u,9007u,9013u,9289u}) {
            resource[14]=id;
            for(auto requestFn:{element,spatial}) {
                assert(requestFn(resource,&pan,127)==123 && resource[3]==127);
                update(123,80,17); assert(recordedVolume==80);
            }
        }
        resource[14]=128001;
        assert(other(resource,&pan,127)==123 && resource[3]==127);
        update(123,80,17); assert(recordedVolume==80);
        assert(element(resource,&pan,127)==123);
        for(int i=0;i<2;++i) {
            SetLastError(4321); update(123,80,17); assert(GetLastError()==4321);
            assert(recordedVolume==scaled(80,percent) && recordedDuration==17 && recordedToken==123);
        }
        otherUpdate(123,80,17); assert(recordedVolume==80);
    }
    InterlockedExchange(&gainPercent,50); update(0,80,17); assert(recordedVolume==80 && recordedToken==0);
    if(argc==4) {
        // External fixture: each DAT path followed by its native mixer classification rows.
        std::ifstream cases(argv[3]); assert(cases);
        std::string line;
        size_t zones=0,checks=0;
        while(std::getline(cases,line)) {
            if(line.starts_with("dat ")) {
                auto zoneIds=scenery::load(line.c_str()+4);
                if(!zoneIds) std::fprintf(stderr,"Could not read %s\n",line.c_str()+4);
                assert(zoneIds);
                scenery::current.store(zoneIds);
                ++zones;
                continue;
            }
            unsigned id=0,keep=0;
            assert(zones && std::sscanf(line.c_str(),"%u %u",&id,&keep)==2);
            resource[14]=id;
            for(auto start:{element,spatial}) for(LONG share:{0,100}) {
                InterlockedExchange(&gainPercent,share);
                assert(start(resource,&pan,127)==123);
                assert(resource[3]==static_cast<uint32_t>(keep ? 127 : scaled(127,share)));
                update(123,80,17);
                assert(recordedVolume==(keep ? 80 : scaled(80,share)));
                assert(action_ramp_level(123,2340)==(keep ? 2340 : 2340*share/100));
                checks+=3;
            }
        }
        assert(checks && zones);
        std::printf("PASS: %zu DATs; %zu start, volume update and ramp checks\n",zones,checks);
        resource[14]=128001;
    }
    for(LONG uiPercent:{100,50,0}) {
        InterlockedExchange(&uiGainPercent,uiPercent); InterlockedExchange(&gainPercent,0);
        for(auto site:audioSites.uiCalls) {
            auto ui=reinterpret_cast<UiFn>(image+site-8);
            SetLastError(4321); assert(ui(resource,64,127)==123 && GetLastError()==4321);
            assert(resource[2]==64 && resource[3]==static_cast<uint32_t>(scaled(127,uiPercent)));
            resource[0]=0xFFFFFFFF; assert(ui(resource,64,90)==-1); resource[0]=123;
        }
        auto unclassifiedUi=reinterpret_cast<UiFn>(image+0x38230);
        assert(unclassifiedUi(resource,64,127)==123 && resource[3]==127);
        assert(element(resource,&pan,127)==123 && resource[3]==0);
    }
    assert(disable_hooks()==MH_OK); assert(bytes_equal(requestTarget,requestPrefix) && bytes_equal(volumeTarget,volumePrefix) && bytes_equal(uiTarget,uiPrefix));
    assert(element(resource,&pan,127)==123 && resource[3]==127);
    resource[0]=0xFFFFFFFF; assert(element(resource,&pan,127)==-1); resource[0]=123;
    Running running{element,resource}; auto thread=CreateThread(nullptr,0,Running::run,&running,0,nullptr); assert(thread);
    for(int i=0;i<10;++i) { assert(enable_hooks()==MH_OK); Sleep(2); assert(disable_hooks()==MH_OK); }
    InterlockedExchange(&running.stop,1); assert(WaitForSingleObject(thread,10000)==WAIT_OBJECT_0); CloseHandle(thread);
    assert(running.calls>0 && running.failures==0);
    HMODULE dll=LoadLibraryA(argv[1]); assert(dll);
    auto create=reinterpret_cast<export_CreatePlugin_f>(GetProcAddress(dll,"expCreatePlugin"));
    auto destroy=reinterpret_cast<export_DestroyPlugin_f>(GetProcAddress(dll,"expDestroyPlugin"));
    auto version=reinterpret_cast<export_GetInterfaceVersion_f>(GetProcAddress(dll,"expGetInterfaceVersion"));
    assert(!GetProcAddress(dll,"expCreatePolPlugin"));
    assert(create&&destroy&&version&&version()==4.30); auto instance=create("");
    assert(instance->GetFlags() & static_cast<uint32_t>(Ashita::PluginFlags::UseCommands));
    assert(instance->GetFlags() & static_cast<uint32_t>(Ashita::PluginFlags::UseDirect3D));
    assert(instance->Direct3DInitialize(nullptr));
    instance->Direct3DPresent(nullptr,nullptr,nullptr,nullptr);
    assert(instance->HandleCommand(0,"/vsound status",false)); assert(!instance->HandleCommand(0,"/other",false));
    assert(!instance->HandleCommand(0,"/rxmix",false));
    assert(instance->HandleCommand(0,"/vanasound",false));
    assert(instance->HandleCommand(0,"/vanasound status",false));
    assert(!instance->HandleCommand(0,"/vanasoundother",false));
    assert(!instance->Initialize(nullptr,nullptr,0)); instance->Release(); destroy(instance); assert(FreeLibrary(dll));
    puts("PASS: x86 request/update detours, caller filtering, gains, repeated updates, ABI, -1 return, scoped sanitizer, concurrency, exports");
}
