// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app/language_mapping.h"
#include "app/options_menu.h"

namespace psmodern::app {
enum class LanguageAction { none,save,close };
// A separate global Save/Cancel, independent of the parent's settings draft.
// Physical navigation is supplied by the same MenuInput as Options; a neutral
// focused snapshot arms it. The owner persists draft(), then calls saved().
class LanguageScreen {
public:
    // One scrolling list (milestone 23, mockup A): the three cartridge
    // choices, every installed script, then Save and Cancel; seven rows show
    // at a time, with the Controls screen's MORE ABOVE / MORE BELOW hints.
    static constexpr unsigned visible_rows=7;
    static constexpr int first_row_y=40,row_step=16,hint_x=32,hint_above_y=24,hint_below_y=152,status_y=160;
    void open(LanguagePreference preference,bool us_available,bool br_available,Language language=Language::english,
              ScriptSet scripts={});
    bool visible() const { return visible_; }
    void close() { visible_=false; }
    LanguagePreference draft() const { return draft_; }
    unsigned selected() const { return selected_; }
    unsigned first_visible() const { return top_; }
    // Choices, then Save and Cancel.
    unsigned rows() const { return offered_.count+2; }
    unsigned save_row() const { return offered_.count; }
    unsigned cancel_row() const { return offered_.count+1; }
    LanguagePreference choice(unsigned row) const;
    bool available(LanguagePreference preference) const;
    LanguageAction update(const MenuInput& input,double now);
    void saved() { close(); }
    void failed() { failed_=true; }
    // A failed write after the installation was read again: the list offers
    // `scripts`, keeps the draft if it is still offered (AUTO otherwise),
    // stays on Save and shows SAVE FAILED.
    void failed(ScriptSet scripts);
    bool save_failed() const { return failed_; }
    // Save found `script` gone from the installation: the list now offers
    // `scripts`, the cursor returns to `draft`, and the status line names
    // the missing script until another choice is made.
    void missing(LanguagePreference script,LanguagePreference draft,ScriptSet scripts);
    std::optional<LanguagePreference> missing_script() const { return missing_; }
    void render(std::span<std::uint32_t> pixels,const RomFont& font,Language language=Language::english) const;
private:
    LanguagePreference draft_=LanguagePreference::native;
    MenuInput previous_;
    OfferedChoices offered_{ScriptSet{}};
    std::optional<LanguagePreference> missing_;
    unsigned selected_=0,top_=0;
    bool visible_=false,armed_=false,failed_=false,us_=false,br_=false;
    double next_repeat_=0;
};
}
