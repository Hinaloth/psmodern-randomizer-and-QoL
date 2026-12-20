// SPDX-License-Identifier: GPL-3.0-or-later
// The randomizer's session in the real frame driver (the randomizer branch). The
// first-dungeon recording plays on a seed's image with Progressive Companions
// and NPC checks on. Once the recording has been through two of Camineet's
// houses and stands on the map, the party stands still and the test sets Myau's join
// marker as the event would, later puts the placeholder item in the bag, then
// sets Suelo's byte and reports a hint person's telling. The driver must give
// Suelo's item without opening any window of the game (it lands in the bag
// and a note says "Received <item>"; the party stays on the map), keep the
// hint up until a button
// press that the game does not receive, join
// Myau and then Odin through the game's own join routine at the exploration
// wait, keep the bank it found, show notices, and play the recording on to
// its end without stopping. Last, with the party standing on the map, the
// test points the CPU at the bag's add routine (00:279F) with an item, as a
// story gift does after closing its window (the hovercraft): the game adds
// it untouched, a note names it, and play comes back. Then a shop visit is staged the same way (00:2BC0 with the
// shop's number in C2DB): the seed puts a Land Rover on the shop's first row,
// the bag already holds one, and the player answers yes and picks it. The
// sale must be refused: the session's notice names the item, no money is
// taken, the bag keeps its one Land Rover, and the shop's goodbye returns the
// party to the map. Last, XP as Item: the 10,000 bundle's chest is marked
// opened and its EXP placeholder put in the bag, as the chest would; the
// session must pay it, raise Alis, Myau and Odin to their levels for 10,000
// at once, have the game's refresh raise their maximum HP, bank Noah's share
// with his level left at 0, and leave the party on the map. The whole run is
// made in both interfaces; in Enhanced the
// interface's own text box must be empty once each window has closed.
#include "app/frame_driver.h"
#include "app/rando_translation.h"
#include "rando/patch.h"
#include "rando/session.h"
#include "replay/recording.h"
#include "rom/rom.h"
#include "rom/sha1.h"
#include <filesystem>
#include <optional>
#include <iostream>
#include <stdexcept>

using namespace psmodern;
namespace {
void check(bool condition, const std::string& message) { if(!condition) throw std::runtime_error(message); }

void run(const std::vector<std::uint8_t>& image, const replay::Recording& rec, const std::filesystem::path& work, bool enhanced) {
        const std::filesystem::path folder=work/(enhanced ? "rando-session-enhanced" : "rando-session");
        std::filesystem::remove_all(folder); std::filesystem::create_directories(folder);

        const rando::Catalog catalog(image);
        rando::Settings settings; settings.seed=2026; settings.companions=true; settings.npc_checks=true; settings.xp_items=true;
        auto placement=rando::generate(catalog,settings);
        std::uint16_t big_flag=0;
        for(std::size_t i=0;i<placement.contents.size();++i)
            if(placement.contents[i].xp==10000) {
                const auto r=catalog.locations()[i].record;
                big_flag=static_cast<std::uint16_t>(image[r+2]|(image[r+3]<<8));
            }
        check(big_flag!=0,"the seed holds the 10,000 bundle");
        // The other bundles go back to the original contents: the recording
        // opens chests on its own, and a note waiting for a press would take
        // one of its presses.
        for(std::size_t i=0;i<placement.contents.size();++i)
            if(placement.contents[i].xp && placement.contents[i].xp!=10000) placement.contents[i]=rando::original_content(catalog.locations()[i]);
        // Suelo gives a known item; Myau's join gives a companion.
        std::size_t healer=0, myau=0;
        for(std::size_t i=0;i<catalog.locations().size();++i) {
            if(catalog.locations()[i].name=="Suelo") healer=i;
            if(catalog.locations()[i].name=="Myau joins") myau=i;
        }
        placement.contents[healer]={0x25,0,false};
        placement.contents[myau]={0,0,true};
        // A shop's first row sells a Land Rover, which the game never lets go.
        std::optional<std::uint8_t> shop;
        for(std::size_t i=0;i<catalog.locations().size() && !shop;++i) {
            const auto& l=catalog.locations()[i];
            if(l.kind==rando::LocationKind::shop_slot && l.slot==0) { shop=l.shop; placement.contents[i]={rando::item::land_rover,0,false}; }
        }
        check(shop.has_value(),"a shop to stage");
        const auto patched=rando::patched_session_image(image,catalog,placement);
        auto session=std::make_shared<rando::Session>(catalog,placement,image);

        app::FrameDriver d(patched,app::SaveStore(folder,identify_digest(sha1(image))));
        if(enhanced) {
            check(!d.choose_options({},false,app::WidescreenMode::off,app::InterfaceMode::enhanced) && !d.power_cycle(),"Enhanced chosen");
            check(d.effective_interface()==app::InterfaceMode::enhanced,"the run is in Enhanced");
        }
        d.set_randomizer(session);
        check(d.randomized(),"the driver has the session");
        auto& m=d.machine();
        auto poke=[&](std::uint16_t a,std::uint8_t v) { m.memory().write(a,v); };
        std::uint64_t walking=0, first_event=0, token_at=0;
        unsigned scenes=0; int last_mode=-1;
        bool stayed_on_map=true;
        std::uint64_t suelo_at=0, message_at=0, message_closed=0, hint_at=0, hint_gone=0;
        bool window_for_item=false, suelo_noted=false;
        std::uint64_t suelo_note=0;
        std::uint64_t gift_at=0, gift_named=0, gift_landed=0, gift_back=0;
        std::uint16_t gift_return=0;
        std::uint64_t shop_at=0, shop_refused=0, shop_back=0, xp_at=0, xp_noted=0, xp_paid=0;
        unsigned hp_before=0;
        std::uint16_t shop_money=0;
        bool message_text_gone=false;
        bool healer_item=false, myau_joined=false, odin_joined=false, saw_notice=false, odin_named=false;
        std::uint64_t note_since=0, timed_since=0, timed_gone=0; std::string note_text;
        for(std::uint64_t n=0;n<rec.frames;++n) {
            auto input=rec.input_at(n);
            if(d.rando_notice() && *d.rando_notice()!=note_text) { note_text=*d.rando_notice(); note_since=n; }
            if(!d.rando_notice()) note_text.clear();
            if(timed_since && !timed_gone && note_since!=timed_since) timed_gone=n;
            if(timed_since && n==timed_since+1790) check(d.rando_notice() && note_since==timed_since,"a note left alone is still up after 29.8 seconds");
            const bool shop_at_pressing=shop_at && !shop_back;
            // From the first event on, the party stands still on the map: the
            // recording never saw what the seed changes. The test presses the
            // button in pulses while a window is open, and once for the hint.
            if(first_event) {
                input={};
                if(m.peek(0xC2D3)!=0) input.pads[0].two=(n/4)%2==0;
                if(shop_at && !shop_back) input.pads[0].two=(n/4)%2==0;     // yes, then the first row
                if(hint_at && n==hint_at+400) input.pads[0].two=true;
                // Notes stay until a press (or 30 seconds): any but the hint,
                // whose own check presses at 400 frames, is dismissed after 40.
                const bool hint=d.rando_notice() && (d.rando_notice()->rfind("Hint: ",0)==0 || d.rando_notice()->rfind("Dica: ",0)==0);
                // The first level-up note is left alone: it must go by itself after 30 seconds.
                const bool timed=d.rando_notice() && (d.rando_notice()->find(" reached level ")!=std::string::npos ||
                                                      d.rando_notice()->find(" chegou ao nível ")!=std::string::npos) && !timed_since;
                if(d.rando_notice() && !hint && !timed && !(timed_since && note_since==timed_since) && n>=note_since+40 && n<note_since+42 &&
                   !shop_at_pressing) input.pads[0].one=true;
                if(timed && !timed_since) timed_since=note_since;
            }
            const auto out=d.run(input);
            check(!d.stopped(),"the game stopped at frame "+std::to_string(n)+": "+d.stopped().value_or(""));
            check(!out.save_error,"save error");
            saw_notice|=d.rando_notice().has_value();
            if(d.rando_notice()) odin_named|=d.rando_notice()->rfind("Odin ",0)==0;     // the cartridge's name
            const bool on_map=m.peek(0xC202)==9;
            walking=on_map ? walking+1 : 0;
            if(m.peek(0xC202)==13 && last_mode!=13) ++scenes;
            last_mode=m.peek(0xC202);
            // The events begin once the recording has been through two
            // scenes (Camineet's houses) and stands on the map a while.
            if(!first_event && scenes>=2 && walking==60) {
                first_event=n;
                check(m.peek(0xC4F0)==0 && m.peek(rando::save_tail::companions)==0,"the party starts alone");
                poke(rando::save_tail::join_marker,1);            // Myau's join event
            }
            if(odin_joined && !suelo_at && walking>=60) {
                suelo_at=n;
                poke(0xC501,1);                                   // talked to Suelo
            }
            if(suelo_at && !healer_item) {
                const auto count=m.peek(rando::party::inventory_count);
                for(unsigned k=0;k<count;++k) healer_item|=m.peek(static_cast<std::uint16_t>(rando::party::inventory+k))==0x25;
                window_for_item|=m.peek(0xC2D3)!=0;
                if(healer_item) {
                    check(!window_for_item,"Suelo's item lands without a window of the game");
                    message_at=message_closed=n;
                    check(session->heard(0x013E),"Uzo's villager's telling is a hint");
                }
            }
            auto received=[&] { return d.rando_notice() && (d.rando_notice()->rfind("Received ",0)==0 || d.rando_notice()->rfind("Recebeu ",0)==0); };
            // Notes show one at a time: Suelo's waits behind the joins' notes.
            if(message_closed && !suelo_noted && received()) { suelo_noted=n<=message_closed+600; suelo_note=n; }
            // Nothing opens: the party stays on the map.
            if(message_closed && n<=message_closed+120 && m.peek(0xC202)!=9) stayed_on_map=false;
            if(message_closed && !hint_at && d.rando_notice_waits() &&
               (d.rando_notice()->rfind("Hint: ",0)==0 || d.rando_notice()->rfind("Dica: ",0)==0)) {
                hint_at=n;
                check(d.rando_notice()->rfind("Hint: ",0)==0 || d.rando_notice()->rfind("Dica: ",0)==0,"the hint is shown");
            }
            if(hint_at && n==hint_at+399) check(d.rando_notice_waits(),"the hint stays up until a button press");
            if(hint_at && n==hint_at+400) {
                check(!d.rando_notice(),"a button press takes the hint away");
                check(m.peek(0xC202)==9,"the game did not take that press (no window opened)");
                hint_gone=n;
            }
            if(enhanced && message_closed && !message_text_gone && n==message_closed+60) {
                check(d.retro_text().lines.empty(),"Enhanced: no text box opened for the item");
                message_text_gone=true;
            }
            // A story gift's add, staged: the CPU goes to 00:279F with an item
            // and a return address, the window closed. The frame must have
            // ended at 00:0055 in the wait for the next frame, which reloads
            // everything it uses, as a gift's own code does after the add.
            if(hint_gone && !gift_at && n>hint_gone+30 && m.peek(0xC202)==9 && m.peek(0xC2D3)==0 && !m.depth() &&
               m.cpu().pc.uint16_value==0x0055 &&
               !d.rando_notice() && m.peek(rando::party::inventory_count)<24) {
                gift_at=n;
                auto& cpu=m.cpu();
                gift_return=cpu.pc.uint16_value;
                const auto sp=static_cast<std::uint16_t>(cpu.sp.uint16_value-2);
                poke(sp,gift_return&0xff); poke(static_cast<std::uint16_t>(sp+1),gift_return>>8);
                cpu.sp.uint16_value=sp;
                poke(rando::party::current_item,0x26);
                cpu.pc.uint16_value=0x279F;
            }
            if(gift_at && !gift_landed) {
                bool landed=false;
                const auto count=m.peek(rando::party::inventory_count);
                for(unsigned k=0;k<count;++k) landed|=m.peek(static_cast<std::uint16_t>(rando::party::inventory+k))==0x26;
                check(m.peek(0xC2D3)==0,"the gift opens no window of the game");
                if(landed) gift_landed=n;
            }
            if(gift_at && !gift_named && received()) gift_named=n;
            if(gift_landed && gift_named && !gift_back && m.peek(0xC2D3)==0 && m.peek(0xC202)==9) gift_back=n;
            if(enhanced && gift_back && n==gift_back+60) check(d.retro_text().lines.empty(),"Enhanced: no text box opened for the gift");
            // A shop visit, staged like the gift: a Land Rover in the bag, the
            // shop's number in C2DB, the CPU at the shop's welcome (00:2BC0)
            // with the wait's address to return to.
            if(gift_back && !shop_at && n>gift_back+60 && m.peek(0xC202)==9 && m.peek(0xC2D3)==0 && !m.depth() &&
               m.cpu().pc.uint16_value==0x0055 && !d.rando_notice() && m.peek(rando::party::inventory_count)<24) {
                shop_at=n;
                const auto count=m.peek(rando::party::inventory_count);
                poke(static_cast<std::uint16_t>(rando::party::inventory+count),rando::item::land_rover);
                poke(rando::party::inventory_count,static_cast<std::uint8_t>(count+1));
                poke(rando::party::money,0x10); poke(static_cast<std::uint16_t>(rando::party::money+1),0x27);   // 10000 meseta
                shop_money=0x2710;
                poke(0xC2DB,*shop);
                auto& cpu=m.cpu();
                const auto sp=static_cast<std::uint16_t>(cpu.sp.uint16_value-2);
                poke(sp,0x55); poke(static_cast<std::uint16_t>(sp+1),0x00);
                cpu.sp.uint16_value=sp;
                cpu.pc.uint16_value=0x2BC0;
            }
            if(shop_at && !shop_refused && d.rando_notice() && d.rando_notice()->find(" LANDROVR.")!=std::string::npos) shop_refused=n;
            if(shop_at && !shop_back && n>shop_at+10 && m.peek(0xC2D3)==0 && m.peek(0xC202)==9 && m.cpu().pc.uint16_value==0x0055 && !m.depth())
                shop_back=n;
            // XP as Item: the bundle's chest opened and its placeholder in the bag.
            if(shop_back && !xp_at && n>shop_back+30 && m.peek(0xC202)==9 && m.peek(0xC2D3)==0 && !m.depth() && !d.rando_notice() &&
               m.peek(rando::party::inventory_count)<24) {
                xp_at=n;
                hp_before=m.peek(0xC406);
                poke(big_flag,0xFF);
                const auto count=m.peek(rando::party::inventory_count);
                poke(static_cast<std::uint16_t>(rando::party::inventory+count),rando::item::xp_token);
                poke(rando::party::inventory_count,static_cast<std::uint8_t>(count+1));
            }
            if(xp_at && !xp_paid && m.peek(0xC405)==21) xp_paid=n;
            if(xp_at && !xp_noted && d.rando_notice() && (*d.rando_notice()=="Received 10000 XP" || *d.rando_notice()=="Recebeu 10000 XP")) xp_noted=n;
            if(first_event && !myau_joined && m.peek(0xC4F0)==1 && (m.peek(0xC410)&1) && m.peek(0xC415)==1) {
                myau_joined=true;
                check(m.peek(rando::save_tail::companions)==1,"the session counted Myau");
                check(m.peek(0xC416)>0 && m.peek(0xC411)==m.peek(0xC416),"Myau's stats come from the game's refresh (HP full)");
            }
            if(myau_joined && !token_at && walking>=60) {
                token_at=n;
                const auto count=m.peek(rando::party::inventory_count);
                poke(static_cast<std::uint16_t>(rando::party::inventory+count),rando::item::companion_token);
                poke(rando::party::inventory_count,static_cast<std::uint8_t>(count+1));
            }
            if(token_at && !odin_joined && m.peek(0xC4F0)==2 && (m.peek(0xC420)&1)) {
                odin_joined=true;
                check(m.peek(0xC425)==1,"Odin joins at level one");
                check(m.peek(0xC426)>0 && m.peek(0xC421)==m.peek(0xC426),"Odin's stats come from the game's refresh (HP full)");
                check(m.peek(0xC42A)==image[0x2474] && m.peek(0xC42B)==image[0x2478],"Odin gets the original join's gear");
                const auto count=m.peek(rando::party::inventory_count);
                for(unsigned k=0;k<count;++k)
                    check(m.peek(static_cast<std::uint16_t>(rando::party::inventory+k))!=rando::item::companion_token,"the placeholder is taken out of the bag");
                check(m.memory().banks()[2]==m.peek(0xFFFF),"the bank register and its shadow agree after the join");
            }
        }
        check(first_event>0,"the recording reached free exploration");
        check(healer_item,"Suelo's item arrived");
        check(stayed_on_map,"the party stayed on the map");
        check(suelo_noted,"a note named Suelo's item as it landed");
        check(hint_gone>hint_at && hint_at>message_closed,"the hint came after the note and went at the press (suelo "+std::to_string(suelo_at)+" message "+std::to_string(message_at)+"-"+std::to_string(message_closed)+" hint "+std::to_string(hint_at)+"-"+std::to_string(hint_gone)+")");
        check(myau_joined,"Myau joined through the join routine");
        check(odin_joined,"the placeholder brought Odin");
        const auto paid=m.peek(rando::save_tail::paid);
        check(paid!=0,"the delivered events are marked paid");
        check(saw_notice,"notices were shown");
        check(odin_named,"Odin's notice names him as the cartridge does");
        check(session->messages_heard()>0,"the driver reports the game's messages from 01:575A");
        check(gift_back>=gift_landed && gift_landed>=gift_at && gift_named>=gift_at && gift_named,"the staged gift landed, a note named it, play came back ("+std::to_string(gift_at)+"/"+std::to_string(gift_named)+"/"+std::to_string(gift_landed)+"/"+std::to_string(gift_back)+" hint "+std::to_string(hint_gone)+" frames "+std::to_string(rec.frames)+")");
        check(!enhanced || message_text_gone,"Enhanced: the text box was checked");
        check(shop_refused>shop_at && shop_back>shop_refused,"the staged sale was refused with the notice and the shop closed ("+std::to_string(shop_at)+"/"+
              std::to_string(shop_refused)+"/"+std::to_string(shop_back)+")");
        check((m.peek(rando::party::money)|(m.peek(static_cast<std::uint16_t>(rando::party::money+1))<<8))==shop_money,"the refused sale took no money");
        unsigned rovers=0;
        for(unsigned k=0;k<m.peek(rando::party::inventory_count);++k) rovers+=m.peek(static_cast<std::uint16_t>(rando::party::inventory+k))==rando::item::land_rover;
        check(rovers==1,"the bag keeps its one Land Rover");
        if(enhanced) check(d.retro_text().lines.empty() && d.retro_windows().open.none(),"Enhanced: the shop's windows are gone");
        check(xp_paid>xp_at && xp_noted>=xp_at,"the XP bundle was paid and noted ("+std::to_string(xp_at)+"/"+std::to_string(xp_paid)+"/"+std::to_string(xp_noted)+")");
        auto xp=[&](std::uint16_t rec) { return unsigned(m.peek(static_cast<std::uint16_t>(rec+3))|(m.peek(static_cast<std::uint16_t>(rec+4))<<8)); };
        check(m.peek(0xC405)==21 && m.peek(0xC415)==20 && m.peek(0xC425)==19,"Alis, Myau and Odin reached their levels for 10,000 ("+
              std::to_string(m.peek(0xC405))+", "+std::to_string(m.peek(0xC415))+", "+std::to_string(m.peek(0xC425))+")");
        check(m.peek(0xC406)>hp_before,"the game's refresh raised Alis's maximum HP ("+std::to_string(hp_before)+" to "+std::to_string(m.peek(0xC406))+")");
        check(m.peek(0xC435)==0 && xp(0xC430)>=10000,"Noah banked his share, level still 0");
        unsigned tokens=0;
        for(unsigned k=0;k<m.peek(rando::party::inventory_count);++k) tokens+=m.peek(static_cast<std::uint16_t>(rando::party::inventory+k))==rando::item::xp_token;
        check(tokens==0,"the EXP placeholder left the bag");
        check(m.peek(0xC202)==9,"the party is on the map");
        check(timed_since && timed_gone>=timed_since+1800 && timed_gone<=timed_since+1802,
              "a note left alone gives way after 30 seconds ("+std::to_string(timed_since)+" to "+std::to_string(timed_gone)+")");
        std::filesystem::remove_all(folder);
        std::cout<<(enhanced ? "Enhanced" : "Original")<<": events at frame "<<first_event<<", placeholder at "<<token_at<<", Suelo's item "<<message_at<<" (note "<<suelo_note<<")"
                 <<", hint "<<hint_at<<"-"<<hint_gone<<", gift "<<gift_at<<"/"<<gift_named<<"/"<<gift_landed<<"/"<<gift_back
                 <<", refused sale "<<shop_at<<"/"<<shop_refused<<"/"<<shop_back
                 <<", XP "<<xp_at<<"/"<<xp_paid<<" (Alis max HP "<<hp_before<<" to "<<unsigned(m.peek(0xC406))<<")\n";
}
}

int main(int argc, char** argv) {
    try {
        if(argc<4) { std::cerr<<"usage: psmodern_rando_session_tests <us-rom> <recordings-dir> <work-dir>\n"; return 2; }
        const auto image=read_rom_image(argv[1]);
        // The US or the Brazilian cartridge, with its own recording folder.
        {
            // The retranslation's copy for a seed: the placeholder is "Ally",
            // Scion's secret takes its item's entry, and dialogue is left as it is.
            const rando::Catalog catalog(image);
            rando::Settings settings; settings.seed=7; settings.companions=true;
            auto placement=rando::generate(catalog,settings);
            placement.contents[*catalog.secret_gift()]={0x3A,0,false};      // the Amber Eye
            app::TranslationPack pack;
            const unsigned record=3;
            const auto named=[](const char* text,unsigned article) {
                app::TranslationName n; n.name=text; n.article=article; n.parts.push_back({0,text}); return n;
            };
            pack.added[0].emplace();
            pack.added[0]->script=app::ScriptId::fr;
            for(auto* v:{&pack.edited,&pack.literal,&*pack.added[0]}) {
                v->items.assign(65,named("Thing",1));
                v->items[0x3B]=named("Gas Mask",1);
                v->items[0x3A]=named("Amber Eye",2);
                v->articles={{"a ","an ","the "}};
                v->records.resize(record+1);
                v->records[record]={{app::TranslationOp::text,"Surprised? A Gas Mask is only 1000 meseta!"}};
            }
            const auto seeded=app::seed_translation(pack,catalog,placement);
            for(const auto* v:{&seeded->edited,&seeded->literal,&*seeded->added[0]}) {
                check(v->records[record].front().text=="Surprised? A Gas Mask is only 1000 meseta!","dialogue is left as it is");
                check(v->items[0x40].name=="Amber Eye" && v->items[0x40].article==2,"Scion's secret is the Amber Eye");
            }
            check(seeded->edited.items[0x3F].name=="Ally" && seeded->edited.items[0x3F].text(0)=="Ally","the placeholder is Ally");
            check(seeded->added[0]->items[0x3F].name=="Alli\xc3\xa9" && seeded->added[0]->items[0x3F].article==1,
                  "a milestone 23 script names the placeholder in its language, with the replaced item's article");
            check(pack.edited.items[0x40].name=="Thing","the installed pack is left as it was");
        }
        const auto rec=replay::read(std::filesystem::path(argv[2])/"first-dungeon.psrec");
        run(image,rec,argv[3],false);
        run(image,rec,argv[3],true);
        std::cout<<"rando session tests passed\n";
        return 0;
    } catch(const std::exception& e) {
        std::cerr<<"FAIL: "<<e.what()<<"\n";
        return 1;
    }
}
