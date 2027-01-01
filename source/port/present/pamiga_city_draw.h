/* Amiga city artwork and layout, HUNK18 37048 and helpers44000..44b30.
 * All values are supplied by a read-only core observer. No game-rule calls. */
#ifndef CIV_PAMIGA_CITY_DRAW_H
#define CIV_PAMIGA_CITY_DRAW_H
#include "pamiga_map.h"

typedef struct PamigaCityUnit {
    uint8_t record[12];
    uint8_t food, shields, unhappy;
    uint8_t home[40];
} PamigaCityUnit;
typedef struct PamigaCityBuilding {
    uint8_t id, wonder;
    uint8_t name[64];
} PamigaCityBuilding;
typedef struct PamigaCityView {
    uint8_t title[128], production_name[96];
    int city, owner, human, cx, cy, population, specialists;
    uint16_t specialist_types;
    int happy, unhappy, overflow;
    int food, shields, multiplier, production, cost;
    int food_yield, shield_yield, trade_yield, consumption, support, corruption;
    int luxury, tax, science, granary, automatic, panel;
    uint32_t worked;
    int16_t dx[21], dy[21], yields[21][3];
    uint8_t blocked[5][5];
    uint8_t visible[21];
    PamigaCityUnit supported[128], present[18];
    int supported_count, present_count;
    PamigaCityBuilding buildings[46];
    int building_count, building_start;
    uint8_t routes[3][96];
    int pollution;
    int capital_x, route_x[3], route_y[3];
    uint32_t buildings_mask;
    int16_t happiness[5][3];
    int sold, must_change;
    int happy_buildings[3], happy_building_count;
    int happy_units[3], happy_unit_count, happy_military_unhappy;
} PamigaCityView;

/* Caller must validate the snapshot and lifetime of the live map source.
 * Unsupported panel bodies must be rejected by the observer's admission. */
void pamiga_city_draw(PamigaCanvas *canvas, const PamigaMapArt *art,
                       const PmapSrc *map, const PamigaCityView *view);
void pamiga_city_draw_improvements(PamigaCanvas *canvas,const PamigaMapArt *art,const PamigaCityView *view);
#endif
