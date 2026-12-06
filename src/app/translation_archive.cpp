// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/translation_archive.h"
#include "rom/sha256.h"
#include <miniz.h>
#include <algorithm>
#include <fstream>
#include <set>
#include <stdexcept>
#include <vector>

namespace psmodern::app {
namespace {
struct Member { std::string_view name; std::size_t size; std::string_view digest; };
constexpr Member manifest[]={
#include "translation_manifest.inc"
#include "translation_manifest_added.inc"
};
constexpr std::string_view prefix="psrp-2.6.1/psrp/";
constexpr unsigned entry_limit=2000, member_limit=4*1024*1024, total_limit=8*1024*1024;
[[noreturn]] void invalid(const char* reason) { throw std::runtime_error(reason); }
unsigned word(std::span<const unsigned char> bytes,std::size_t pos) {
    return bytes[pos] | unsigned(bytes[pos+1])<<8;
}
std::size_t dword(std::span<const unsigned char> b,std::size_t p) {
    return word(b,p) | (std::uint32_t(word(b,p+2))<<16);
}
// Bound the central directory before handing it to the reader. GitHub's
// source archive uses a single disk and ordinary 32-bit ZIP records.
unsigned directory_count(std::span<const unsigned char> bytes) {
    if (bytes.size()>translation_zip_limit || bytes.size()<22) invalid("Invalid translation ZIP size.");
    const auto last=bytes.size()-22;
    for (auto pos=last;;--pos) {
        if (dword(bytes,pos)==0x06054b50 && word(bytes,pos+20)==last-pos) {
            const auto count=word(bytes,pos+10);
            const auto start=dword(bytes,pos+16);
            if (word(bytes,pos+4) || word(bytes,pos+6) || !count || count>entry_limit ||
                count!=word(bytes,pos+8) || start>pos || dword(bytes,pos+12)!=pos-start)
                invalid("Unsupported translation ZIP directory.");
            auto entry=start;
            for (unsigned i=0;i<count;++i) {
                if (pos-entry<46 || dword(bytes,entry)!=0x02014b50) invalid("Invalid translation ZIP entry.");
                const auto length=46u+word(bytes,entry+28)+word(bytes,entry+30)+word(bytes,entry+32);
                if (length>pos-entry) invalid("Truncated translation ZIP directory.");
                entry+=length;
            }
            if (entry!=pos) invalid("Inconsistent translation ZIP entry count.");
            return count;
        }
        if (!pos || last-pos==65535) break;
    }
    invalid("Missing translation ZIP directory.");
}
std::string checked_path(std::string_view name) {
    if (name.empty() || name.find_first_of("\\:")!=name.npos ||
        std::ranges::any_of(name,[](unsigned char c){return c<32 || c>=127;})) invalid("Invalid translation ZIP path.");
    if (name.back()=='/') name.remove_suffix(1);
    std::string canonical(name);
    while (true) {
        const auto slash=name.find('/');
        const auto part=name.substr(0,slash);
        if (part.empty() || part.back()=='.' || part.back()==' ') invalid("Ambiguous translation ZIP path.");
        if (slash==name.npos) break;
        name.remove_prefix(slash+1);
    }
    for (char& c:canonical) if (c>='A' && c<='Z') c+=('a'-'A');
    return canonical;
}
struct Reader {
    mz_zip_archive zip{};
    ~Reader(){ if (zip.m_pState) mz_zip_reader_end(&zip); }
};
}
TranslationMembers read_translation_archive(std::span<const unsigned char> bytes) {
    const auto count=directory_count(bytes);
    Reader reader;
    auto& zip=reader.zip;
    if (!mz_zip_reader_init_mem(&zip,bytes.data(),bytes.size(),0) || zip.m_total_files!=count ||
        mz_zip_is_zip64(&zip)) invalid("Cannot open translation ZIP.");
    std::map<std::string,bool> paths;
    std::map<std::size_t,std::size_t> extents;
    TranslationMembers result;
    std::size_t total=0;
    for (unsigned i=0;i<count;++i) {
        mz_zip_archive_file_stat stat{};
        if (!mz_zip_reader_file_stat(&zip,i,&stat)) invalid("Invalid translation ZIP member.");
        std::string_view name(stat.m_filename);
        const auto local=stat.m_local_header_ofs;
        if (mz_zip_reader_get_filename(&zip,i,nullptr,0)!=name.size()+1 ||
            local>bytes.size()-30 || dword(bytes,local)!=0x04034b50 ||
            word(bytes,local+6)!=stat.m_bit_flag || word(bytes,local+8)!=stat.m_method ||
            word(bytes,local+26)!=name.size() || name.size()>bytes.size()-local-30 ||
            !std::equal(name.begin(),name.end(),reinterpret_cast<const char*>(bytes.data()+local+30)) ||
            !mz_zip_validate_file(&zip,i,MZ_ZIP_FLAG_VALIDATE_HEADERS_ONLY))
            invalid("Inconsistent translation ZIP member.");
        const auto data=local+30+name.size()+word(bytes,local+28);
        if (stat.m_bit_flag || (stat.m_method!=0 && stat.m_method!=8) ||
            dword(bytes,local+14)!=stat.m_crc32 || dword(bytes,local+18)!=stat.m_comp_size ||
            dword(bytes,local+22)!=stat.m_uncomp_size || data>zip.m_central_directory_file_ofs ||
            stat.m_comp_size>zip.m_central_directory_file_ofs-data ||
            bool(stat.m_is_directory)!=name.ends_with('/') || (stat.m_is_directory && stat.m_uncomp_size))
            invalid("Inconsistent local translation ZIP metadata.");
        if (!extents.emplace(local,data+stat.m_comp_size).second) invalid("Overlapping translation ZIP members.");
        if (((stat.m_external_attr>>28)&15)==10 || !paths.emplace(checked_path(name),stat.m_is_directory).second)
            invalid("Duplicate path or symbolic link in translation ZIP.");
        if (!name.starts_with(prefix)) continue;
        name.remove_prefix(prefix.size());
        const auto* member=std::ranges::find(manifest,name,&Member::name);
        if (member==std::end(manifest)) continue;
        if (stat.m_is_directory || stat.m_uncomp_size!=member->size || member->size>member_limit ||
            member->size>total_limit-total) invalid("Unexpected translation member size.");
        total+=member->size;
        auto& content=result[std::string(name)];
        content.resize(member->size);
        if (!mz_zip_reader_extract_to_mem(&zip,i,content.data(),content.size(),0) ||
            sha256({reinterpret_cast<const unsigned char*>(content.data()),content.size()})!=member->digest)
            invalid("Translation member differs from SMS Power! v2.6.1.");
    }
    std::size_t previous_end=0;
    for (const auto& [start,end]:extents) {
        if (start<previous_end) invalid("Overlapping translation ZIP members.");
        previous_end=end;
    }
    for (const auto& [path,directory]:paths) {
        if (directory) continue;
        const auto child=path+'/';
        const auto next=paths.lower_bound(child);
        if (next!=paths.end() && next->first.starts_with(child)) invalid("Translation ZIP file also used as directory.");
    }
    if (result.size()!=std::size(manifest)) throw TranslationSourceRequired();
    return result;
}
TranslationMembers read_translation_archive(const std::filesystem::path& path) {
    if (!std::filesystem::is_regular_file(path)) invalid("Expected a translation ZIP file.");
    const auto size=std::filesystem::file_size(path);
    if (size>translation_zip_limit) invalid("Translation ZIP exceeds 64 MiB.");
    std::vector<unsigned char> bytes(size);
    std::ifstream stream(path,std::ios::binary);
    if (!stream.read(reinterpret_cast<char*>(bytes.data()),bytes.size()) || stream.peek()!=EOF || stream.bad())
        invalid("Cannot read translation ZIP.");
    return read_translation_archive(bytes);
}
}
