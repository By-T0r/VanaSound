#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <memory>
#include <vector>

namespace scenery {
using Ids = std::vector<uint32_t>;
inline std::atomic<std::shared_ptr<const Ids>> current;
using Tag = std::array<char,4>;

inline bool protected_folder(const std::vector<Tag>& folders) {
    if(folders.size()<2) return false;
    const auto& root=folders[1];
    for(const char* name:{"door","lift","xdoo","effe","mode","weat"})
        if(std::memcmp(root.data(),name,4)==0) return true;
    const auto& object=folders.back();
    const bool mechanism=(object[0]=='@' || object[0]=='_') && object[1]>='0' && object[1]<='9';
    return mechanism && (folders.size()==2 || (folders.size()==3 && std::memcmp(root.data(),"even",4)==0));
}

inline std::shared_ptr<const Ids> load(const char* path) {
    std::ifstream file(path,std::ios::binary|std::ios::ate);
    const std::streamoff end=file.tellg();
    if(end<16) return {};
    auto ids=std::make_shared<Ids>();
    std::vector<Tag> folders;
    std::streamoff offset=0;
    while(end-offset>=16) {
        file.seekg(offset);
        struct { Tag name; uint32_t meta; uint32_t reserved[2]; } section{};
        if(!file.read(reinterpret_cast<char*>(&section),sizeof section)) return {};
        const auto size=((section.meta>>7)&0xfffff)*16;
        if(size==0 || size>end-offset) return {};
        const auto kind=section.meta&127;
        if(kind==1) folders.push_back(section.name);
        else if(kind==0 && !folders.empty()) folders.pop_back();
        else if(kind==61 && protected_folder(folders)) {
            struct { char signature[8]; uint32_t id; } sound{};
            if(size<sizeof section+sizeof sound || !file.read(reinterpret_cast<char*>(&sound),sizeof sound)) return {};
            if(std::memcmp(sound.signature,"SeSep",5)==0) ids->push_back(sound.id);
        }
        offset+=size;
    }
    if(offset!=end || !folders.empty()) return {};
    std::sort(ids->begin(),ids->end());
    ids->erase(std::unique(ids->begin(),ids->end()),ids->end());
    return ids;
}
}
