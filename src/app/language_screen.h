// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app/language_mapping.h"
#include "app/options_menu.h"

namespace psmodern::app {
enum class LanguageAction { none,save,close,translations };
std::string_view language_display_name(LanguagePreference choice,Language language);

class LanguageScreen {
public:
    static constexpr unsigned visible_rows=4;
    void open(LanguagePreference preference,bool us_available,bool br_available,Language native=Language::english,
              ScriptSet scripts={},bool launcher=true,bool japanese_available=false);
    void show_sms();
    bool visible() const { return visible_; }
    void close() { visible_=false; }
    LanguagePreference draft() const { return draft_; }
    unsigned selected() const { return selected_; }
    unsigned first_visible() const { return top_; }
    unsigned choice_count() const;
    unsigned save_row() const { return choice_count(); }
    bool sms_source() const { return sms_; }
    LanguagePreference choice(unsigned row) const;
    bool available(LanguagePreference preference) const;
    LanguageAction update(const MenuInput& input,double now);
    void saved() { close(); }
    void failed();
    void failed(ScriptSet scripts);
    bool save_failed() const { return failed_; }
    void missing(LanguagePreference choice,LanguagePreference draft,ScriptSet scripts);
    std::optional<LanguagePreference> missing_choice() const { return missing_; }
    void render(std::span<std::uint32_t> pixels,Language language) const;
private:
    void source(bool sms);
    void focus(unsigned row);
    bool manage_pack() const { return sms_ && launcher_; }
    LanguagePreference active_=LanguagePreference::native,draft_=LanguagePreference::native;
    Language native_=Language::english;
    SettingsNavigation navigation_;
    ScriptSet scripts_{};
    OfferedChoices offered_{ScriptSet{}};
    std::optional<LanguagePreference> missing_;
    unsigned selected_=0,top_=0;
    bool visible_=false,failed_=false,us_=false,br_=false,japanese_=false,sms_=false,launcher_=true;
};
}
