// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/settings.h"
#include <algorithm>
#include <sstream>
#include <stdexcept>
#include <charconv>
#include <vector>

namespace psmodern::app {
namespace {
void valid(const SettingsRecord& record) {
    if(record.digest.size()!=64 || record.digest.find_first_not_of("0123456789abcdef")!=std::string::npos)
        throw std::runtime_error("Invalid settings SRAM SHA-256.");
    game::validate(record.options);
    if(record.automap.value<AutomapMode::off || record.automap.value>AutomapMode::side)
        throw std::runtime_error("Invalid automap mode.");
    if(record.interface_preference!=InterfaceMode::original && record.interface_preference!=InterfaceMode::enhanced)
        throw std::runtime_error("Invalid interface preference.");
    if(record.widescreen<WidescreenMode::off || record.widescreen>WidescreenMode::fill)
        throw std::runtime_error("Invalid widescreen mode.");
}
}
std::optional<SettingsRecord> SettingsImage::select(std::string_view digest) const {
    if(pending && pending->digest==digest)return pending;
    if(committed.digest==digest)return committed;
    if(backup && backup->digest==digest)return backup;
    return {};
}
std::optional<game::Options> SettingsImage::matching(std::string_view digest) const {
    if(const auto record=select(digest))return record->options;
    return {};
}
namespace {
// The dialect of a file: PSModern's own formats, the randomizer branch's
// former numbering (7 to 11), or its own header.
enum class Dialect { upstream, branch_legacy, branch };
unsigned percent(const std::string& text) {
    unsigned value=0;
    if(text.empty() || text.find_first_not_of("0123456789")!=std::string::npos ||
       std::from_chars(text.data(),text.data()+text.size(),value).ec!=std::errc{})
        throw std::runtime_error("Invalid settings percentage token.");
    return value;
}
bool flag(std::istringstream& row,const char* what) {
    std::string token;
    if(!(row>>token) || (token!="0" && token!="1"))throw std::runtime_error(std::string("Invalid settings ")+what+" token.");
    return token=="1";
}
std::vector<std::string> words(const std::string& line) {
    std::istringstream row(line);std::vector<std::string> out;std::string word;
    while(row>>word)out.push_back(word);
    return out;
}
}
SettingsImage parse_settings(std::string_view text) {
    if(text.empty() || text.size()>1024)throw std::runtime_error("Invalid settings file size.");
    std::istringstream input{std::string(text)};std::string line;
    if(!std::getline(input,line))throw std::runtime_error("Unsupported settings format or version.");
    int version=0;Dialect dialect=Dialect::upstream;
    if(line=="psmodern-randomizer-options 1") {version=8;dialect=Dialect::branch;}
    else if(line.starts_with("psmodern-options ") && line.size()<=19) {
        const auto number=line.substr(17);
        if(number=="1" || number=="2" || number=="3" || number=="4" || number=="5" || number=="6" || number=="7" || number=="8" ||
           number=="9" || number=="10" || number=="11")
            version=std::stoi(number);
    }
    if(!version)throw std::runtime_error("Unsupported settings format or version.");
    std::vector<std::string> rows;
    while(std::getline(input,line))rows.push_back(line);
    if(rows.size()<3)throw std::runtime_error("Incomplete settings file.");
    if(rows.size()>3)throw std::runtime_error("Trailing settings data.");
    if(dialect==Dialect::upstream && version>=9)dialect=Dialect::branch_legacy;
    else if(dialect==Dialect::upstream && version==7) {
        // PSModern's 7 carries a meseta rate after the interface field.
        if(words(rows[0]).size()==7)dialect=Dialect::branch_legacy;
    } else if(dialect==Dialect::upstream && version==8) {
        for(const auto& row:rows) {
            const auto w=words(row);
            if(w.size()>7 && w[7]=="1")dialect=Dialect::branch_legacy;
        }
    }
    auto record=[&](const std::string& text,std::string_view name,bool optional)->std::optional<SettingsRecord> {
        std::istringstream row(text);std::string label,digest,extra;SettingsRecord result;
        if(!(row>>label>>digest) || label!=name)throw std::runtime_error("Invalid settings record.");
        if(optional && digest=="-") {if(row>>extra)throw std::runtime_error("Invalid empty settings record.");return {};}
        result.digest=digest;
        std::string encounter,experience,automap,widescreen;
        if(!(row>>encounter>>experience))throw std::runtime_error("Invalid settings percentages.");
        if(version>=2) {
            const bool third=dialect==Dialect::branch_legacy ? version>=7 : version>=8;
            if(!(row>>automap) || (automap!="0" && automap!="1" && !(third && automap=="2")))throw std::runtime_error("Invalid settings automap token.");
            if(dialect==Dialect::branch_legacy) {
                // The branch's former 2: the automap on, each floor whole.
                result.automap=automap!="0";result.revealed_map=automap=="2";
            } else result.automap=static_cast<AutomapMode::Value>(automap[0]-'0');
        }
        if(version>=3) {
            if(!(row>>widescreen) || (widescreen!="0" && widescreen!="1" && !(version>=5 && widescreen=="2")))
                throw std::runtime_error("Invalid settings widescreen token.");
            result.widescreen=static_cast<WidescreenMode>(widescreen[0]-'0');
        }
        if(version==4) {
            // The milestone 15 play-test appended a cartridge-fix switch.
            std::string retired;
            if(!(row>>retired) || (retired!="0" && retired!="1"))
                throw std::runtime_error("Invalid legacy settings switch.");
        }
        if(version>=6)
            result.interface_preference=flag(row,"interface") ? InterfaceMode::enhanced : InterfaceMode::original;
        std::string meseta="0";
        if(dialect!=Dialect::branch_legacy && version>=7 && !(row>>meseta))throw std::runtime_error("Invalid settings meseta percentage.");
        if(dialect==Dialect::branch) result.revealed_map=flag(row,"revealed map");
        if((dialect==Dialect::branch_legacy && version>=8) || dialect==Dialect::branch) result.door_keys=flag(row,"door keys");
        if((dialect==Dialect::branch_legacy && version>=9) || dialect==Dialect::branch) {
            result.remember_cursor=flag(row,"cursor");result.hover_button=flag(row,"hover");
        }
        if((dialect==Dialect::branch_legacy && version>=10) || dialect==Dialect::branch) result.fake_walls=flag(row,"fake walls");
        if((dialect==Dialect::branch_legacy && version>=11) || dialect==Dialect::branch) result.pitfalls=flag(row,"pitfalls");
        if(row>>extra)throw std::runtime_error("Trailing settings record data.");
        result.options={percent(encounter),percent(experience),percent(meseta)};
        valid(result);return result;
    };
    SettingsImage result;result.committed=*record(rows[0],"committed",false);
    result.pending=record(rows[1],"pending",true);result.backup=record(rows[2],"backup",true);
    return result;
}
std::string write_settings(const SettingsImage& image) {
    const auto widest=std::max({image.committed.widescreen,
        image.pending ? image.pending->widescreen : WidescreenMode::off,
        image.backup ? image.backup->widescreen : WidescreenMode::off});
    const bool enhanced=image.committed.interface_preference==InterfaceMode::enhanced ||
        (image.pending && image.pending->interface_preference==InterfaceMode::enhanced) ||
        (image.backup && image.backup->interface_preference==InterfaceMode::enhanced);
    // 1.10.2 validates every row, even one it will never select.
    const auto needs_seven=[](const SettingsRecord& record) {
        const auto& options=record.options;
        const auto xp=options.experience_percent;
        return options.meseta_percent!=game::meseta_follows_experience || (xp!=100 && xp!=200 && xp!=400);
    };
    const bool modern=needs_seven(image.committed) || (image.pending && needs_seven(*image.pending)) ||
        (image.backup && needs_seven(*image.backup));
    const bool side=image.committed.automap.value==AutomapMode::side ||
        (image.pending && image.pending->automap.value==AutomapMode::side) ||
        (image.backup && image.backup->automap.value==AutomapMode::side);
    const auto own=[](const std::optional<SettingsRecord>& r) {
        return r && (r->revealed_map || r->door_keys || r->remember_cursor || r->hover_button || r->fake_walls || r->pitfalls);
    };
    const bool branch=own(image.committed) || own(image.pending) || own(image.backup);
    const int version=branch || side ? 8 : modern ? 7 : enhanced ? 6 : widest==WidescreenMode::fill ? 5 : uses_wide_canvas(widest) ? 3 : 2;
    std::string result=branch ? std::string("psmodern-randomizer-options 1\n") : "psmodern-options "+std::to_string(version)+"\n";
    auto record=[&](std::string_view name,const std::optional<SettingsRecord>& value) {
        result+=name;result+=' ';
        if(!value){result+="-\n";return;}
        valid(*value);result+=value->digest+" "+std::to_string(value->options.encounter_percent)+" "+
            std::to_string(value->options.experience_percent)+" "+std::to_string(value->automap.value);
        if(version>=3)result+=" "+std::to_string(static_cast<int>(value->widescreen));
        if(version>=6)result+=value->interface_preference==InterfaceMode::enhanced ? " 1" : " 0";
        if(version>=7)result+=" "+std::to_string(value->options.meseta_percent);
        if(branch) {
            for(const bool on:{value->revealed_map,value->door_keys,value->remember_cursor,value->hover_button,
                               value->fake_walls,value->pitfalls})result+=on ? " 1" : " 0";
        }
        result+='\n';
    };
    record("committed",image.committed);record("pending",image.pending);record("backup",image.backup);return result;
}
}
