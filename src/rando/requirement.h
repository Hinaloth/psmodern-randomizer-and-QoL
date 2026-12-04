// SPDX-License-Identifier: GPL-3.0-or-later
// What a location needs before it can be reached: any one of a few item sets
// (an OR of ANDs). No set at all means "never"; one empty set means "always".
#pragma once
#include "rando/items.h"
#include <algorithm>
#include <vector>

namespace psmodern::rando {
class Requirement {
public:
    static Requirement never() { return {}; }
    static Requirement always() { return all({}); }
    static Requirement all(ItemSet items) { Requirement r; r.options_.push_back(items); return r; }
    bool met(ItemSet have) const {
        return std::any_of(options_.begin(),options_.end(),[&](ItemSet o){ return have.contains(o); });
    }
    bool possible() const { return !options_.empty(); }
    const std::vector<ItemSet>& options() const { return options_; }
    // Either requirement suffices.
    Requirement operator|(const Requirement& other) const {
        Requirement r=*this;
        for(const auto o:other.options_) r.options_.push_back(o);
        r.simplify();
        return r;
    }
    // Both are needed.
    Requirement operator&(const Requirement& other) const {
        Requirement r;
        for(const auto a:options_) for(const auto b:other.options_) r.options_.push_back(a|b);
        r.simplify();
        return r;
    }
    Requirement operator&(ItemSet items) const { return *this & all(items); }
    bool operator==(const Requirement&) const = default;
private:
    // Drops duplicates and every option that asks for more than another one.
    void simplify() {
        std::sort(options_.begin(),options_.end(),[](ItemSet a,ItemSet b){
            return a.count()!=b.count() ? a.count()<b.count() : a<b; });
        std::vector<ItemSet> kept;
        for(const auto o:options_)
            if(std::none_of(kept.begin(),kept.end(),[&](ItemSet k){ return o.contains(k); })) kept.push_back(o);
        options_=std::move(kept);
    }
    std::vector<ItemSet> options_;
};
}
