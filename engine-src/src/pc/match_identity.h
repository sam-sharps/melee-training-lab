/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef PC_MATCH_IDENTITY_H
#define PC_MATCH_IDENTITY_H
/* Native diagnostic labels only. These do not enter the game snapshot, stage
 * format, or simulation. The health recorder copies them at match start. */
#include "pc/match_health.h"
#include <melee/gm/gmvsmelee.h>
#include <melee/gr/grcustomeditcard.h>
#include <melee/gr/grcustommeta.h>
#include <melee/gr/stage.h>
static const char* pc_health_fighter_name(int kind) {
    static const char* const names[]={
        "Captain Falcon","Donkey Kong","Fox","Mr. Game & Watch","Kirby","Bowser",
        "Link","Luigi","Mario","Marth","Mewtwo","Ness","Peach","Pikachu",
        "Ice Climbers","Jigglypuff","Samus","Yoshi","Zelda","Sheik","Falco",
        "Young Link","Dr. Mario","Roy","Pichu","Ganondorf","Master Hand",
        "Wireframe","Wireframe","Giga Bowser","Crazy Hand"};
    return kind>=0 && (unsigned)kind<sizeof names/sizeof *names?names[kind]:"Unknown fighter";
}
static const char* pc_health_stage_name(int kind) {
    static const char* const names[]={
        "Unknown stage","Test","Peach's Castle","Rainbow Cruise","Kongo Jungle",
        "Jungle Japes","Great Bay","Temple","Brinstar","Brinstar Depths",
        "Yoshi's Story","Yoshi's Island","Fountain of Dreams","Green Greens",
        "Corneria","Venom","Pokemon Stadium","Poke Floats","Mute City","Big Blue",
        "Onett","Fourside","Icicle Mountain","Unknown stage","Mushroom Kingdom",
        "Mushroom Kingdom II","Unknown stage","Flat Zone","Dream Land",
        "Yoshi's Island 64","Kongo Jungle 64","Mushroom Kingdom Adventure",
        "Underground Maze","Escape from Brinstar","F-Zero Grand Prix","Unknown stage",
        "Battlefield","Final Destination","Trophy Tussle","Race to the Finish",
        "Mario Target Test","Captain Falcon Target Test","Young Link Target Test",
        "Donkey Kong Target Test","Dr. Mario Target Test","Falco Target Test",
        "Fox Target Test","Ice Climbers Target Test","Kirby Target Test",
        "Bowser Target Test","Link Target Test","Luigi Target Test","Marth Target Test",
        "Mewtwo Target Test","Ness Target Test","Peach Target Test","Pichu Target Test",
        "Pikachu Target Test","Jigglypuff Target Test","Samus Target Test",
        "Sheik Target Test","Yoshi Target Test","Zelda Target Test",
        "Mr. Game & Watch Target Test","Roy Target Test","Ganondorf Target Test",
        "All-Star Rest Area","Home-Run Contest","Trophy Tussle 1","Trophy Tussle 2",
        "Trophy Tussle 3","Custom stage"};
    return kind>=0 && (unsigned)kind<sizeof names/sizeof *names?names[kind]:"Custom stage";
}
static void pc_health_capture_identity(void) {
    const int kind=Stage_8022519C(Stage_80225194());
    int32_t stage=kind;const char* name=pc_health_stage_name(kind);
#if MELEE_STAGE_BUILDER_MOD
    char saved_name[GR_CUSTOM_EDIT_NAME_LENGTH]={0};
    if(Stage_IsCustomStageActive()) {
        const uint32_t identity=grCustomMetaSelectedStageIdentity();
        const GrCustomMetaHeader* package=grCustomMetaGetActiveStagePackage();
        const GrCustomMetaMetadata* metadata=grCustomMetaGetMetadata(package);
        if(identity)stage=(int32_t)identity;
        if(identity && grCustomEditCardGetStageName(identity,saved_name))name=saved_name;
        else if(metadata){
            const char* label=grCustomMetaGetStringByOffset(package,metadata->stage_name_string);
            if(label&&*label)name=label;
        }
    }
#endif
    const int first=gmVsMelee_StartData.players[0].ckind;
    const int second=gmVsMelee_StartData.players[1].ckind;
    pc_match_health_set_metadata(stage,name,first,pc_health_fighter_name(first),second,pc_health_fighter_name(second));
}
#endif
