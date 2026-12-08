// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/retro_play_text.h"
#include <stdexcept>

namespace psmodern::app::retro {
namespace {
// Columns follow PlayLanguage. English and Portuguese are the texts of
// milestones 18 to 22. French serves both French scripts. Abbreviations
// follow each script's menus. The Japanese helps use katakana.
constexpr std::array<PlayTextEntry,play_text_count> entries{{
    {PlayText::transfer,"helpers.transfer",{"Returns to the last church visited.","Retorna à última igreja visitada.","Ramène à la dernière église visitée.","Vuelve a la última iglesia visitada.","Torna a l’última església visitada.","Kehrt zur letzten Kirche zurück.","サイゴニ ヨッタ キョウカイニ モドル"}},
    {PlayText::escape,"helpers.escape",{"Attempts to escape from battle.","Tenta fugir da batalha.","Tente de fuir le combat.","Intenta huir del combate.","Intenta fugir del combat.","Versucht, aus dem Kampf zu fliehen.","タタカイカラ ニゲヨウトスル"}},
    {PlayText::talk,"helpers.talk",{"Tries to speak with an enemy.","Tenta conversar com um inimigo.","Tente de parler à un ennemi.","Intenta hablar con un enemigo.","Intenta parlar amb un enemic.","Versucht, mit einem Gegner zu reden.","テキト ハナソウトスル"}},
    {PlayText::inspect,"helpers.inspect",{"Checks for traps.","Verifica se há armadilhas.","Cherche les pièges.","Busca trampas.","Busca trampes.","Sucht nach Fallen.","ワナガ ナイカ シラベル"}},
    {PlayText::spell_01,"helpers.spell.01",{"Restores up to 20 HP to one ally.","Recupera até 20 PF de um aliado.","Rend jusqu’à 20 HP à un allié.","Restaura hasta 20 PV a un aliado.","Restaura fins a 20 PV a un aliat.","Heilt einen Gefährten um bis zu 20 LP.","ミカタヒトリノ HPヲ サイダイ20 カイフク"}},
    {PlayText::spell_02,"helpers.spell.02",{"Restores up to 80 HP to one ally.","Recupera até 80 PF de um aliado.","Rend jusqu’à 80 HP à un allié.","Restaura hasta 80 PV a un aliado.","Restaura fins a 80 PV a un aliat.","Heilt einen Gefährten um bis zu 80 LP.","ミカタヒトリノ HPヲ サイダイ80 カイフク"}},
    {PlayText::spell_03,"helpers.spell.03",{"Guards the party against physical attacks.","Protege o grupo de golpes físicos.","Protège le groupe des attaques physiques.","Protege al grupo de ataques físicos.","Protegeix el grup d’atacs físics.","Schützt die Gruppe vor Schlägen.","ゼンインヲ ブツリコウゲキカラ マモル"}},
    {PlayText::spell_04,"helpers.spell.04",{"Guards against physical and magic attacks.","Protege de golpes físicos e mágicos.","Protège des attaques physiques et magiques.","Protege de ataques físicos y mágicos.","Protegeix d’atacs físics i màgics.","Schützt vor Schlägen und Zaubern.","ブツリト マホウノ コウゲキヲ フセグ"}},
    {PlayText::spell_05,"helpers.spell.05",{"Strikes twice, choosing foes at random.","Atinge inimigos ao acaso duas vezes.","Frappe deux fois des cibles au hasard.","Golpea dos veces a enemigos al azar.","Colpeja dues vegades enemics a l’atzar.","Trifft zweimal zufällige Gegner.","テキヲ ランダムニ エランデ 2カイ コウゲキ"}},
    {PlayText::spell_06,"helpers.spell.06",{"Strikes the enemy group.","Atinge o grupo inimigo.","Frappe le groupe ennemi.","Golpea al grupo enemigo.","Colpeja el grup enemic.","Trifft die Gegnergruppe.","テキグループヲ コウゲキスル"}},
    {PlayText::spell_07,"helpers.spell.07",{"Strikes three times, choosing foes at random.","Atinge inimigos ao acaso três vezes.","Frappe trois fois des cibles au hasard.","Golpea tres veces a enemigos al azar.","Colpeja tres vegades enemics a l’atzar.","Trifft dreimal zufällige Gegner.","テキヲ ランダムニ エランデ 3カイ コウゲキ"}},
    {PlayText::spell_08,"helpers.spell.08",{"May prevent an enemy from acting.","Pode impedir um inimigo de agir.","Peut ligoter un ennemi.","Puede atar a un enemigo.","Pot lligar un enemic.","Kann einen Gegner fesseln.","テキヒトリノ ウゴキヲ トメルコトガアル"}},
    {PlayText::spell_0a,"helpers.spell.0a",{"Raises one ally’s attack.","Aumenta o ataque de um aliado.","Augmente l’attaque d’un allié.","Sube el ataque de un aliado.","Augmenta l’atac d’un aliat.","Erhöht die Stärke eines Gefährten.","ミカタヒトリノ コウゲキリョクヲ アゲル"}},
    {PlayText::spell_0b,"helpers.spell.0b",{"May lower an enemy’s attack.","Pode reduzir o ataque de um inimigo.","Peut réduire l’attaque d’un ennemi.","Puede bajar el ataque enemigo.","Pot reduir l’atac d’un enemic.","Kann die Stärke eines Gegners senken.","テキノ コウゲキリョクガ サガルコトガアル"}},
    {PlayText::spell_0c,"helpers.spell.0c",{"Disarms a trap in a chest or passage.","Desarma armadilhas em baús ou passagens.","Désamorce le piège d’un coffre ou passage.","Desactiva la trampa de un cofre o pasaje.","Desactiva trampes de cofres o passatges.","Entschärft Fallen in Truhen und Gängen.","タカラバコヤ ツウロノ ワナヲ ハズス"}},
    {PlayText::spell_0d,"helpers.spell.0d",{"Takes the party out of a dungeon.","Leva o grupo para fora da masmorra.","Fait sortir le groupe du donjon.","Saca al grupo de la mazmorra.","Treu el grup de la masmorra.","Bringt die Gruppe aus dem Dungeon.","ダンジョンノ ソトニ デル"}},
    {PlayText::spell_0e,"helpers.spell.0e",{"Opens a sealed magic door.","Abre uma porta selada por magia.","Ouvre une porte magique scellée.","Abre una puerta sellada con magia.","Obre una porta amb segell màgic.","Entsiegelt eine magische Tür.","フウインサレタ マホウノ トビラヲ アケル"}},
    {PlayText::spell_0f,"helpers.spell.0f",{"Revives an ally with full HP and MP.","Revive um aliado com todos os PF e PM.","Ranime un allié, HP et MP au maximum.","Resucita a un aliado con PV y PM al máximo.","Ressuscita un aliat amb PV i PM al màxim.","Belebt einen Gefährten mit vollen LP und MP.","ミカタヲ ソセイ HPト MPハ ゼンカイ"}},
    {PlayText::item_04,"helpers.item.04",{"Can also be used to escape a fight.","Também permite tentar fugir da luta.","Permet aussi de tenter de fuir.","También sirve para intentar huir.","També serveix per intentar fugir.","Auch für Fluchtversuche.","タタカイカラ ニゲルノニモ ツカエル"}},
    {PlayText::item_09_0b_0d,"helpers.item.09_0b_0d",{"Fires at the enemy group.","Dispara contra o grupo inimigo.","Tire sur le groupe ennemi.","Dispara al grupo enemigo.","Dispara al grup enemic.","Feuert auf die Gegnergruppe.","テキグループニ ハッシャスル"}},
    {PlayText::item_1f,"helpers.item.1f",{"Can turn aside a petrifying gaze.","Pode desviar um olhar petrificante.","Peut dévier un regard pétrifiant.","Puede desviar una mirada petrificante.","Pot desviar una mirada petrificant.","Kann versteinernde Blicke abwehren.","セキカノ シセンヲ フセグコトガアル"}},
    {PlayText::item_21,"helpers.item.21",{"Drives across deserts and rough ground.","Cruza desertos e terrenos difíceis.","Traverse déserts et terrains difficiles.","Cruza desiertos y terrenos difíciles.","Travessa deserts i terrenys difícils.","Fährt durch Wüsten und raues Gelände.","サバクヤ アレチヲ ハシレル"}},
    {PlayText::item_22,"helpers.item.22",{"Carries the party across water.","Transporta o grupo pela água.","Transporte le groupe sur l’eau.","Lleva al grupo sobre el agua.","Porta el grup sobre l’aigua.","Bringt die Gruppe übers Wasser.","ミズノ ウエヲ ワタレル"}},
    {PlayText::item_23,"helpers.item.23",{"Clears a path through ice.","Abre caminho pelo gelo.","Fend la glace.","Abre paso por el hielo.","Obre camí pel gel.","Bahnt Wege durchs Eis.","コオリヲ クダイテ ススム"}},
    {PlayText::item_24,"helpers.item.24",{"Restores up to 10 HP to one ally.","Recupera até 10 PF de um aliado.","Rend jusqu’à 10 HP à un allié.","Restaura hasta 10 PV a un aliado.","Restaura fins a 10 PV a un aliat.","Heilt einen Gefährten um bis zu 10 LP.","ミカタヒトリノ HPヲ サイダイ10 カイフク"}},
    {PlayText::item_25,"helpers.item.25",{"Restores up to 40 HP to one ally.","Recupera até 40 PF de um aliado.","Rend jusqu’à 40 HP à un allié.","Restaura hasta 40 PV a un aliado.","Restaura fins a 40 PV a un aliat.","Heilt einen Gefährten um bis zu 40 LP.","ミカタヒトリノ HPヲ サイダイ40 カイフク"}},
    {PlayText::item_26,"helpers.item.26",{"Leads the party out of a dungeon.","Guia o grupo para fora da masmorra.","Guide le groupe hors du donjon.","Guía al grupo fuera de la mazmorra.","Guia el grup fora de la masmorra.","Führt die Gruppe aus dem Dungeon.","ダンジョンノ ソトニ デル"}},
    {PlayText::item_27,"helpers.item.27",{"Lights up a dark dungeon.","Ilumina uma masmorra escura.","Éclaire un donjon sombre.","Ilumina una mazmorra oscura.","Il·lumina una masmorra fosca.","Erhellt dunkle Dungeons.","クラヤミノ ダンジョンヲ テラス"}},
    {PlayText::item_2b,"helpers.item.2b",{"Can undo petrification.","Pode reverter a petrificação.","Peut annuler la pétrification.","Puede curar la petrificación.","Pot desfer la petrificació.","Kann Versteinerung heilen.","セキカヲ ナオセル"}},
    {PlayText::item_2c,"helpers.item.2c",{"Dissolves certain materials.","Dissolve certos materiais.","Dissout certains matériaux.","Disuelve ciertos materiales.","Dissol certs materials.","Löst gewisse Stoffe auf.","トクテイノ モノヲ トカス"}},
    {PlayText::item_2d,"helpers.item.2d",{"Unlocks an ordinary locked dungeon door.","Abre portas de masmorra com fechadura.","Ouvre les portes de donjon fermées à clé.","Abre puertas de mazmorra bajo llave.","Obre portes de masmorra amb pany.","Entriegelt normale Dungeontüren.","ダンジョンノ カギツキトビラヲ アケル"}},
    {PlayText::item_2e,"helpers.item.2e",{"Helps with enemy speech or trap inspection.","Ajuda a falar com inimigos ou detectar armadilhas.","Aide à parler aux ennemis ou à trouver les pièges.","Ayuda a hablar con enemigos o a hallar trampas.","Ajuda a parlar amb enemics o a trobar trampes.","Hilft, mit Gegnern zu reden oder Fallen zu finden.","テキトノ カイワヤ ワナノ ハッケンニ ヤクダツ"}},
    {PlayText::item_2f,"helpers.item.2f",{"Kindles the light needed to gather fruit.","Fornece a luz usada para colher frutos.","Donne la lumière pour cueillir les fruits.","Da la luz para recoger frutos.","Dona la llum necessària per collir fruits.","Spendet Licht zum Ernten der Früchte.","ミヲ トルタメノ アカリヲ トモス"}},
    {PlayText::item_30,"helpers.item.30",{"Reveals a hidden castle.","Revela um castelo oculto.","Révèle un château caché.","Revela un castillo oculto.","Revela un castell ocult.","Enthüllt ein verborgenes Schloss.","カクレタ シロヲ アラワス"}},
    {PlayText::item_31,"helpers.item.31",{"Can transform a certain companion.","Pode transformar um dos companheiros.","Peut transformer un des compagnons.","Puede transformar a cierto compañero.","Pot transformar un dels companys.","Kann einen Gefährten verwandeln.","アル ナカマヲ ヘンシンサセル"}},
    {PlayText::item_32,"helpers.item.32",{"Pilots the party’s spacecraft.","Pilota a nave do grupo.","Pilote le vaisseau du groupe.","Pilota la nave del grupo.","Pilota la nau del grup.","Steuert das Raumschiff.","ウチュウセンヲ ソウジュウスル"}},
    {PlayText::item_33,"helpers.item.33",{"Grants passage past the road guards.","Permite passar pela guarda da estrada.","Permet de passer le poste de garde.","Permite pasar el puesto de control.","Permet passar el control del camí.","Gewährt Durchlass bei den Straßenwachen.","ミハリノ マエヲ トオレル"}},
    {PlayText::item_34,"helpers.item.34",{"Allows travel through the spaceport.","Permite viajar pelo porto espacial.","Permet de voyager par le spatioport.","Permite viajar por el puerto espacial.","Permet viatjar pel port espacial.","Für Reisen über den Weltraumbahnhof.","ウチュウコウカラ タビダテル"}},
    {PlayText::item_35,"helpers.item.35",{"Shows which way you face in a dungeon.","Mostra sua direção na masmorra.","Indique l’orientation dans un donjon.","Indica adónde miras en la mazmorra.","Mostra l’orientació a la masmorra.","Zeigt im Dungeon die Blickrichtung.","ダンジョンデ ムイテイル ホウコウガ ワカル"}},
    {PlayText::item_36,"helpers.item.36",{"A gift that can open the way.","Um presente que pode liberar a passagem.","Un présent qui peut ouvrir la voie.","Un regalo que puede abrir el paso.","Un regal que pot obrir el pas.","Ein Geschenk, das den Weg ebnen kann.","ミチヲ ヒラク オクリモノ"}},
    {PlayText::item_37,"helpers.item.37",{"Introduces the bearer to a new ally.","Apresenta o portador a um novo aliado.","Présente son porteur à un nouvel allié.","Te presenta a un nuevo aliado.","Presenta el portador a un nou aliat.","Führt zu einem neuen Gefährten.","アタラシイ ナカマニ アエル"}},
    {PlayText::item_38,"helpers.item.38",{"A vessel for gathering rare fruit.","Recipiente para colher frutos raros.","Un vase pour les fruits rares.","Una olla para recoger frutos raros.","Una olla per collir fruits rars.","Ein Topf für seltene Früchte.","メズラシイ ミヲ トル ウツワ"}},
    {PlayText::item_39,"helpers.item.39",{"Lights dark dungeons while carried.","Ilumina masmorras enquanto estiver na bolsa.","Éclaire les donjons sombres si on le porte.","Ilumina mazmorras si va en la bolsa.","Il·lumina masmorres si és al sac.","Erhellt dunkle Dungeons schon im Gepäck.","モッテイルダケデ ダンジョンヲ テラス"}},
    {PlayText::item_3a,"helpers.item.3a",{"Can be traded for a torch.","Pode ser trocado por uma tocha.","S’échange contre une torche.","Canjeable por una antorcha.","Bescanviable per una torxa.","Gegen eine Fackel tauschbar.","タイマツト コウカンデキル"}},
    {PlayText::item_3b,"helpers.item.3b",{"Protects the party from poison gas.","Protege o grupo do gás venenoso.","Protège le groupe des gaz toxiques.","Protege al grupo del gas venenoso.","Protegeix el grup del gas verinós.","Schützt die Gruppe vor Giftgas.","ドクガスカラ ミカタヲ マモル"}},
    {PlayText::item_3c,"helpers.item.3c",{"Wards off a deadly enemy attack.","Protege de um ataque inimigo mortal.","Pare une attaque ennemie mortelle.","Protege de un ataque mortal.","Protegeix d’un atac enemic mortal.","Wehrt einen tödlichen Angriff ab.","テキノ ヒッサツコウゲキヲ フセグ"}},
    {PlayText::item_3d_3f,"helpers.item.3d_3f",{"A keepsake.","Uma lembrança.","Un souvenir.","Un recuerdo.","Un record.","Ein Andenken.","オモイデノ シナ"}},
    {PlayText::item_3e,"helpers.item.3e",{"Opens locked and magic dungeon doors.","Abre portas trancadas ou mágicas.","Déverrouille même les portes magiques.","Abre puertas bajo llave o mágicas.","Obre portes amb pany o màgiques.","Entriegelt normale und magische Türen.","カギヤ マホウデ トジタ トビラヲ アケル"}},
    {PlayText::item_40,"helpers.item.40",{"Ask the merchant about this.","Pergunte ao comerciante.","En parler au marchand.","Pregunta al comerciante.","Pregunta al comerciant.","Händler danach fragen.","ショウニンニ キイテミル"}},
    {PlayText::item_weapon,"helpers.item.weapon",{"Equip to change attack power.","Equipe para mudar o poder de ataque.","L’équiper change l’attaque.","Equípalo: cambia el ataque.","Equipa’l: canvia l’atac.","Ausrüsten, um die Stärke zu ändern.","ソウビスルト コウゲキリョクガ カワル"}},
    {PlayText::item_armor,"helpers.item.armor",{"Equip to change defense.","Equipe para mudar a defesa.","L’équiper change la défense.","Equípalo: cambia la defensa.","Equipa’l: canvia la defensa.","Ausrüsten, um die Abwehr zu ändern.","ソウビスルト ボウギョリョクガ カワル"}},
    {PlayText::money_bag,"screen.money.bag",{"Bag","Bolsa","Sac","Bolsa","Sac","Tasche","モチモノ"}},
    {PlayText::meseta,"screen.meseta",{"Meseta","Meseta","Mesetas","Mesetas","Mesetas","Meseta","メセタ"}},
    {PlayText::hp,"screen.hp",{"HP","PF","HP","PV","PV","LP","HP"}},
    {PlayText::mp,"screen.mp",{"MP","PM","MP","PM","PM","MP","MP"}},
    {PlayText::attack,"screen.attack",{"ATK","ATQ","ATT","ATQ","ATAC","Stärke","ATK"}},
    {PlayText::def,"screen.def",{"DEF","DEF","DÉF","DEF","DEF","Abwehr","DEF"}},
    {PlayText::exp,"screen.exp",{"EXP","PE","EXP","EXP","EXP","Erfahrung","EXP"}},
    {PlayText::next,"screen.next",{"NEXT","PRÓX.","SUIV.","SIG.","SEG.","Nächste","ツギ"}},
    {PlayText::level,"screen.level",{"LV ","NV ","NIV ","NV ","NIV ","Stufe ","LV "}},
    {PlayText::slot_weapon,"screen.slot.weapon",{"Weapon","Arma","Arme","Arma","Arma","Waffe","ブキ"}},
    {PlayText::slot_armor,"screen.slot.armor",{"Armor","Armadura","Armure","Armadura","Armadura","Rüstung","ヨロイ"}},
    {PlayText::slot_shield,"screen.slot.shield",{"Shield","Escudo","Bouclier","Escudo","Escut","Schild","タテ"}},
    {PlayText::page_hint,"screen.page_hint",{"Left/Right or confirm to change page.","Esq./Dir. ou confirme para mudar de página.","Gauche/Droite ou valider pour défiler.","Izq./Der. o confirma para hojear.","Esq./Dreta o confirma per canviar de pàgina.","Links/Rechts oder bestätigen: blättern.","サユウ カ ケッテイデ ページヲ メクル"}},
    {PlayText::equip_who,"screen.equip.who",{"Who will equip it?","Quem vai equipar?","Qui va l’équiper ?","¿Quién lo equipa?","Qui l’equiparà?","Wer legt es an?","ダレガ ソウビスル?"}},
    {PlayText::equip_cannot,"screen.equip.cannot",{" cannot equip this."," não pode equipar."," ne peut l’équiper."," no puede equiparlo."," no ho pot equipar."," kann es nicht anlegen."," ハ ソウビデキナイ"}},
    {PlayText::equip_already,"screen.equip.already",{" already has this equipped."," já está com este item."," porte déjà l’objet."," ya lo tiene equipado."," ja ho té equipat."," trägt es schon."," ハ スデニ ソウビシテイル"}},
    {PlayText::equipped_mark,"screen.equipped_mark",{"Eq.","Eq.","Éq.","Eq.","Eq.","Ausger.","ソウビ"}},
    {PlayText::who,"screen.who",{"Who?","Quem?","Qui ?","¿Quién?","Qui?","Wer?","ダレニ?"}},
    {PlayText::choose_ally,"screen.choose_ally",{"Choose an ally.","Escolha um aliado.","Choisir un allié.","Elige un aliado.","Tria un aliat.","Gefährten wählen.","ミカタヲ エラブ"}},
}};
constexpr bool ordered() {
    for(std::size_t i=0;i<entries.size();++i)if(static_cast<std::size_t>(entries[i].id)!=i)return false;
    return true;
}
static_assert(ordered(),"the table follows the PlayText enumeration");
}

std::span<const PlayTextEntry,play_text_count> play_text_entries() { return entries; }
std::string_view play_text(PlayText id,PlayLanguage language) {
    const auto index=static_cast<std::size_t>(id);
    const auto column=static_cast<std::size_t>(language);
    if(index>=entries.size() || column>=play_language_count)throw std::invalid_argument("Unknown in-play text.");
    return entries[index].text[column];
}
}
