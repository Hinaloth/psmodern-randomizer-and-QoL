// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/save_times.h"
#include "rom/sha256.h"
#include <charconv>
#include <ctime>
#include <span>
#include <sstream>
#include <stdexcept>

namespace psmodern::app {
namespace {
constexpr std::string_view header="psmodern-save-times 1";
}

std::string saved_block_digest(const Memory::CartridgeRam& image,unsigned slot) {
    namespace d=game::dungeon;
    if (!slot || slot>d::save_slots || !image[d::slot_used_flag(slot)]) return {};
    return sha256(std::span(image).subspan(d::slot_offset(slot),d::game_block_bytes));
}

SaveTimes parse_save_times(std::string_view text) {
    if (text.size()>save_times_max_bytes) throw std::runtime_error("Save times file too large.");
    std::istringstream input{std::string(text)};
    std::string line;
    auto next=[&] {
        if (!std::getline(input,line)) return false;
        if (line.ends_with('\r')) line.pop_back();
        return true;
    };
    if (!next() || line!=header) throw std::runtime_error("Unsupported save times format.");
    SaveTimes times{};
    while (next()) {
        if (line.size()<68 || line[0]<'1' || line[0]>'5' || line[1]!=' ' || line[66]!=' ')
            throw std::runtime_error("Invalid save time record.");
        auto& record=times[line[0]-'1'];
        if (!record.digest.empty()) throw std::runtime_error("Duplicate save time slot.");
        record.digest=line.substr(2,64);
        if (record.digest.find_first_not_of("0123456789abcdef")!=std::string::npos)
            throw std::runtime_error("Invalid save time digest.");
        const auto end=line.data()+line.size();
        const auto [p,ec]=std::from_chars(line.data()+67,end,record.seconds);
        if (ec!=std::errc{} || p!=end || format_save_time(record.seconds).empty())
            throw std::runtime_error("Invalid save time.");
    }
    return times;
}

std::string write_save_times(const SaveTimes& times) {
    std::string result(header);
    result+='\n';
    for (unsigned i=0;i<times.size();++i) {
        const auto& record=times[i];
        if (!record.digest.empty())
            result+=std::to_string(i+1)+" "+record.digest+" "+std::to_string(record.seconds)+"\n";
    }
    return result;
}

std::string format_save_time(std::int64_t seconds) {
    if (seconds<=0 || seconds>253402300799LL) return {};
    const auto t=static_cast<std::time_t>(seconds);
    if (static_cast<std::int64_t>(t)!=seconds) return {};
    std::tm local{};
#ifdef _WIN32
    if (localtime_s(&local,&t)!=0) return {};
#else
    if (!localtime_r(&t,&local)) return {};
#endif
    char stamp[17];
    if (local.tm_year>8099 || std::strftime(stamp,sizeof stamp,"%Y-%m-%d %H:%M",&local)!=16) return {};
    return stamp;
}
}
