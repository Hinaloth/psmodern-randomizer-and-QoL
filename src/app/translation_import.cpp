// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/translation_import.h"
#include "rom/sha256.h"
#include <fstream>
#include <cstdio>
#include <cerrno>

namespace psmodern::app {
namespace {
constexpr auto filename="sms-power-v2.6.1.pack";
struct Entry { std::string_view name; std::size_t size; std::string_view digest; };
constexpr Entry entries[]={
#include "translation_manifest.inc"
};
constexpr auto cache_size=[] {std::size_t n=0;for (const auto& e:entries) n+=e.size;return n;}();
std::filesystem::path folder(const std::filesystem::path& root) {
    auto path=root/"translations";
    std::filesystem::create_directories(path);
    return path;
}
}
InstalledTranslation load_translation(const std::filesystem::path& root) {
    try {
        auto file=root/"translations"/filename;
        if (!std::filesystem::exists(file)) return {};
        auto cache=read_text_file(file,cache_size,"translation pack");
        if (cache.size()!=cache_size) throw std::runtime_error("Incomplete translation pack.");
        TranslationMembers members;
        std::string_view next(cache);
        for (const auto& e:entries) {
            const auto part=next.substr(0,e.size);
            if (sha256({reinterpret_cast<const unsigned char*>(part.data()),part.size()})!=e.digest)
                throw std::runtime_error("Installed translation pack failed verification.");
            members.emplace(e.name,part);
            next.remove_prefix(e.size);
        }
        return {std::make_shared<TranslationPack>(parse_translation(members)),{}};
    } catch(const std::exception& e) { return {nullptr,e.what()}; }
}
TranslationImport::TranslationImport(const std::filesystem::path& root)
    :root_(folder(root)),lock_(root_/"import.lock") {
    // Reclaim only our own staging names, under the same lock as the picker.
    for (const auto& file:std::filesystem::directory_iterator(root_)) {
        const auto name=file.path().filename().u8string();
        const bool provider_file=name.starts_with(u8"picked-") && name.ends_with(u8".zip") &&
            name.size()>11 && name.find_first_not_of(u8"0123456789-",7)==name.size()-4;
        if ((name==u8"import.stage" || provider_file) && !std::filesystem::is_directory(file.symlink_status()))
            std::filesystem::remove(file.path());
    }
}
InstalledTranslation TranslationImport::publish(const std::filesystem::path& source) {
    const auto stage=root_/"import.stage";
    if (!std::filesystem::is_regular_file(source)) throw std::runtime_error("Choose a translation ZIP file.");
    std::ifstream in(source,std::ios::binary);
#ifdef _WIN32
    auto* handle=_wfopen(stage.c_str(),L"wbx");
#else
    auto* handle=std::fopen(stage.c_str(),"wbx");
#endif
    if (!handle) throw std::system_error(errno,std::generic_category(),"Creating translation staging file");
    struct Cleanup {
        std::filesystem::path file;
        ~Cleanup(){std::error_code ignored;std::filesystem::remove(file,ignored);}
    } cleanup{stage};
    std::unique_ptr<std::FILE,decltype(&std::fclose)> out(handle,&std::fclose);
    std::array<char,32768> chunk;
    std::size_t total=0;
    do {
        in.read(chunk.data(),chunk.size());
        const auto read=in.gcount();
        total+=read;
        if (total>translation_zip_limit) throw std::runtime_error("Translation ZIP exceeds 64 MiB.");
        if (std::fwrite(chunk.data(),1,read,out.get())!=static_cast<std::size_t>(read)) throw std::runtime_error("Cannot stage translation ZIP.");
    } while (in);
    const auto closed=std::fclose(out.release());
    if (!in.eof() || in.bad() || closed) throw std::runtime_error("Cannot copy translation ZIP.");
    return install(read_translation_archive(stage));
}
InstalledTranslation TranslationImport::publish(std::span<const unsigned char> archive) {
    return install(read_translation_archive(archive));
}
InstalledTranslation TranslationImport::install(const TranslationMembers& members) {
    auto pack=std::make_shared<TranslationPack>(parse_translation(members));
    std::string cache;
    cache.reserve(cache_size);
    for (const auto& e:entries) cache+=members.at(std::string(e.name));
    try { atomic_text(root_/filename,cache); }
    catch(const PublishedWithoutSync& e) {return {std::move(pack),e.what()};}
    return {std::move(pack),{}};
}
}
