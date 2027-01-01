/*
 * pamiga_core.h - what the Amiga and Atari ST scenes share to read the core.
 *
 * PA_<global>: the virtual address of a core global the scenes read. These are the VA_<global> values of
 * core/gen/civ_layout.h, named here so that the presentation layer does not compile against the generated
 * layout (as present/dos/pdos_menu.c names its own); tests/test_pamiga_core.c checks every name of
 * PA_CORE_NAMES against civ_layout.h, so a new PA_ name goes into that list too.
 *
 * Under the observer: core_word (a signed 16-bit read of the core's memory; a failed read returns 0 and
 * clears *ok when ok is given), core_click_at (a move, press and release at a host point) and core_click
 * (those at the centre of a shown, enabled window's first visible rectangle). They replace the copies the
 * scenes had (2026-10-29, the integration's remaining open items).
 */
#ifndef PAMIGA_CORE_H
#define PAMIGA_CORE_H

#include <stdint.h>
#include <string.h>
#include "host.h"
#include "w16_obs.h"

#define PA_g_activeNuclearUnits          0x12D84160u
#define PA_g_activeUnits                 0x12D8412Eu
#define PA_g_advanceSource               0x12D836B0u
#define PA_g_aliveCivsMask               0x12D842F8u
#define PA_g_altCivSetMask               0x13080020u
#define PA_g_capitalX                   0x12D8391Eu
#define PA_g_cities                      0x142054FCu
#define PA_g_cityHappyCount              0x126000DEu
#define PA_g_cityInfoPanelMode           0x12500002u
#define PA_g_cityLuxury                  0x126000DCu
#define PA_g_cityNames                   0x12D804DAu
#define PA_g_cityRadiusDX                0x12580000u
#define PA_g_cityRadiusDY                0x12600000u
#define PA_g_cityScience                 0x126000E2u
#define PA_g_cityScreenPort              0x12600070u
#define PA_g_cityShieldTotal             0x126000D8u
#define PA_g_citySpecialistCount         0x126000D4u
#define PA_g_cityTax                     0x126000D2u
#define PA_g_cityTrade                   0x126000DAu
#define PA_g_cityUnhappyCount            0x126000E0u
#define PA_g_cityYields                  0x126000D6u
#define PA_g_civAdjectives               0x12D803DAu
#define PA_g_civAttributes               0x14201CA0u
#define PA_g_civKnownAdvances            0x12D83F0Eu
#define PA_g_civLightColor               0x12D845CEu
#define PA_g_civPluralNames              0x12D802DAu
#define PA_g_civRank                     0x12D83E9Eu
#define PA_g_civResearchProgress         0x12D84434u
#define PA_g_civScoreTotal               0x12D84464u
#define PA_g_civTechCount                0x12D83F5Eu
#define PA_g_civUnitCount                0x12D83EEEu
#define PA_g_clickX                      0x13280010u
#define PA_g_clickY                      0x1328000Eu
#define PA_g_conquestVictory             0x13080024u
#define PA_g_currentCity                 0x126000B2u
#define PA_g_dialogMenuMode              0x14180008u
#define PA_g_difficultyLevel             0x12D842F6u
#define PA_g_diplomacyStatus             0x12D83A0Au
#define PA_g_dirDX                       0x12C80000u
#define PA_g_dirDY                       0x12D00000u
#define PA_g_futureTechCount             0x12A80022u
#define PA_g_gameOptions                 0x12D00064u
#define PA_g_gameRuleFlags               0x12D83E9Cu
#define PA_g_gameYear                    0x12D842FAu
#define PA_g_government                  0x12D83B8Au
#define PA_g_graf                        0x14209960u
#define PA_g_hallOfFame                  0x142052A8u
#define PA_g_humanPlayer                 0x12D84300u
#define PA_g_improvementTypes            0x14201924u
#define PA_g_leaderAnimDisabled          0x13780056u
#define PA_g_leaderDialog                0x142031B4u
#define PA_g_leaderMood                  0x1358000Au
#define PA_g_leaderNames                 0x12D801DAu
#define PA_g_leaderScreenActive          0x13600028u
#define PA_g_leaderTitles                0x12D8003Au
#define PA_g_mapSprites                  0x14209350u
#define PA_g_mapWindowPort               0x12B00004u
#define PA_g_menuColumns                 0x1418000Au
#define PA_g_menuDisabledMask            0x12D824DAu
#define PA_g_menuSelection               0x12B0009Cu
#define PA_g_messagePicture              0x14180006u
#define PA_g_messagePictureCaptions      0x14204996u
#define PA_g_messageText                 0x12D824FAu
#define PA_g_messageUnderscoreAsList     0x12D824DCu
#define PA_g_miniPalaceShapes            0x14209632u
#define PA_g_mouseClickButton            0x13280012u
#define PA_g_offscreenPort               0x12D844A4u
#define PA_g_palaceSectionLevel          0x135000DCu
#define PA_g_palaceSectionVariant        0x135000C4u
#define PA_g_peaceTurns                  0x12D838F0u
#define PA_g_pediaEntryCount             0x12880014u
#define PA_g_pediaItemsCopy              0x14205222u
#define PA_g_pediaSectionEnds            0x1288000Au
#define PA_g_pediaSectionIds             0x12880000u
#define PA_g_playerCivId                 0x12D84454u
#define PA_g_pollutedTileCount           0x12D842F4u
#define PA_g_replayLog                   0x139003AFu
#define PA_g_replayLogLength             0x13880000u
#define PA_g_replayMode                 0x1390009Cu
#define PA_g_replayNearestCityDist       0x1420B1A4u
#define PA_g_reportPort                  0x12380000u
#define PA_g_researchCostLeaderBonus     0x12A80020u
#define PA_g_researchTarget              0x12D00062u
#define PA_g_scoreCitizenPoints          0x1420516Au
#define PA_g_scoreRowSpacing             0x142007DCu
#define PA_g_scoreWonderPoints           0x1420516Cu
#define PA_g_spaceshipArrivalYear        0x12900752u
#define PA_g_spaceshipArrivedCiv         0x12A8000Au
#define PA_g_spaceshipFlags              0x12D000B6u
#define PA_g_spaceshipHabitation         0x12900762u
#define PA_g_spaceshipLaunchYear         0x1290018Eu
#define PA_g_spaceshipPartTiles          0x14205246u
#define PA_g_spaceshipPort               0x129000D2u
#define PA_g_starX                       0x12900166u
#define PA_g_starY                       0x1290013Eu
#define PA_g_statusIconShapes            0x142098E4u
#define PA_g_statusWindowPort            0x12B00034u
#define PA_g_textSubstParams             0x13C80000u
#define PA_g_treasury                    0x12D84444u
#define PA_g_unhappyOverflow             0x126000AEu
#define PA_g_unitTypes                   0x14201A38u
#define PA_g_units                       0x142062FCu
#define PA_g_unitsInProduction           0x12D83F6Eu
#define PA_g_unitsLost                   0x12D82B90u
#define PA_g_wonderCities                0x12D8393Eu
#define PA_g_wonderObsoleteAdvance       0x12C00000u
#define PA_g_worldMapWindowPort          0x12B0001Cu

#define PA_CORE_NAMES(X) \
    X(g_activeNuclearUnits) \
    X(g_activeUnits) \
    X(g_advanceSource) \
    X(g_aliveCivsMask) \
    X(g_altCivSetMask) \
    X(g_capitalX) \
    X(g_cities) \
    X(g_cityHappyCount) \
    X(g_cityInfoPanelMode) \
    X(g_cityLuxury) \
    X(g_cityNames) \
    X(g_cityRadiusDX) \
    X(g_cityRadiusDY) \
    X(g_cityScience) \
    X(g_cityScreenPort) \
    X(g_cityShieldTotal) \
    X(g_citySpecialistCount) \
    X(g_cityTax) \
    X(g_cityTrade) \
    X(g_cityUnhappyCount) \
    X(g_cityYields) \
    X(g_civAdjectives) \
    X(g_civAttributes) \
    X(g_civKnownAdvances) \
    X(g_civLightColor) \
    X(g_civPluralNames) \
    X(g_civRank) \
    X(g_civResearchProgress) \
    X(g_civScoreTotal) \
    X(g_civTechCount) \
    X(g_civUnitCount) \
    X(g_clickX) \
    X(g_clickY) \
    X(g_conquestVictory) \
    X(g_currentCity) \
    X(g_dialogMenuMode) \
    X(g_difficultyLevel) \
    X(g_diplomacyStatus) \
    X(g_dirDX) \
    X(g_dirDY) \
    X(g_futureTechCount) \
    X(g_gameOptions) \
    X(g_gameRuleFlags) \
    X(g_gameYear) \
    X(g_government) \
    X(g_graf) \
    X(g_hallOfFame) \
    X(g_humanPlayer) \
    X(g_improvementTypes) \
    X(g_leaderAnimDisabled) \
    X(g_leaderDialog) \
    X(g_leaderMood) \
    X(g_leaderNames) \
    X(g_leaderScreenActive) \
    X(g_leaderTitles) \
    X(g_mapSprites) \
    X(g_mapWindowPort) \
    X(g_menuColumns) \
    X(g_menuDisabledMask) \
    X(g_menuSelection) \
    X(g_messagePicture) \
    X(g_messagePictureCaptions) \
    X(g_messageText) \
    X(g_messageUnderscoreAsList) \
    X(g_miniPalaceShapes) \
    X(g_mouseClickButton) \
    X(g_offscreenPort) \
    X(g_palaceSectionLevel) \
    X(g_palaceSectionVariant) \
    X(g_peaceTurns) \
    X(g_pediaEntryCount) \
    X(g_pediaItemsCopy) \
    X(g_pediaSectionEnds) \
    X(g_pediaSectionIds) \
    X(g_playerCivId) \
    X(g_pollutedTileCount) \
    X(g_replayLog) \
    X(g_replayLogLength) \
    X(g_replayMode) \
    X(g_replayNearestCityDist) \
    X(g_reportPort) \
    X(g_researchCostLeaderBonus) \
    X(g_researchTarget) \
    X(g_scoreCitizenPoints) \
    X(g_scoreRowSpacing) \
    X(g_scoreWonderPoints) \
    X(g_spaceshipArrivedCiv) \
    X(g_spaceshipFlags) \
    X(g_spaceshipHabitation) \
    X(g_spaceshipLaunchYear) \
    X(g_spaceshipPartTiles) \
    X(g_spaceshipPort) \
    X(g_starX) \
    X(g_starY) \
    X(g_statusIconShapes) \
    X(g_statusWindowPort) \
    X(g_textSubstParams) \
    X(g_treasury) \
    X(g_unhappyOverflow) \
    X(g_unitTypes) \
    X(g_units) \
    X(g_unitsInProduction) \
    X(g_unitsLost) \
    X(g_wonderCities) \
    X(g_wonderObsoleteAdvance) \
    X(g_worldMapWindowPort)

#if CIV_OBSERVER
static inline int core_word(uint32_t address, int *ok)
{
    int good = 0;
    uint16_t v = w16q_rd16((vptr_t)address, &good);
    if (ok != NULL && !good) *ok = 0;
    return v < 32768u ? (int)v : (int)v - 65536;
}

/* out[0..2]: a move to (x, y), a left press and a release there. Returns 3. */
static inline int core_click_at(int x, int y, HostEvent *out)
{
    memset(out, 0, 3u * sizeof *out);
    out[0].type = HOST_EV_MOUSEMOVE; out[0].x = (int16_t)x; out[0].y = (int16_t)y;
    out[1] = out[0]; out[1].type = HOST_EV_LBUTTONDOWN; out[1].buttons = 1;
    out[2] = out[0]; out[2].type = HOST_EV_LBUTTONUP;
    return 3;
}

/* A click at the centre of window h's first visible rectangle; 0 when h is not shown, enabled and visible
   or max is under 3. */
static inline int core_click(uint16_t h, HostEvent *out, int max)
{
    W16qWnd w;
    W16qRgn vis;
    W16Rect r;
    if (max < 3 || h == 0 || !w16q_wnd(h, &w) || !w.shown || !w.enabled || w16q_wnd_vis(h, &vis) != 0 || vis.n == 0)
        return 0;
    r = vis.r[0];
    if (r.l >= r.r || r.t >= r.b) return 0;
    return core_click_at((r.l + r.r) / 2, (r.t + r.b) / 2, out);
}
#endif

#endif
