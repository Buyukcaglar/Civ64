/*
 * pdosx_route.h - MODERN-52: the calls of code outside present/dos into the DOS profile, sent to its instances
 * (pdosx_api.h).  Included after every present/dos header of the file (a later declaration of one of these names
 * would not compile).  The selected instance (the one shown) answers the filter stage, windowless play, the slot
 * screens and the present layer; the map layer's calls go to the instance it is bound to (pdosx_map, the selected
 * one once the switch has moved the map layer); the calls every instance must see go to all of them.
 */
#ifndef PDOSX_ROUTE_H
#define PDOSX_ROUTE_H

#include "dosx/pdosx_api.h"
#include "dosx/pdosx_bsync.h"

/* the selected instance */
#define pdos_adapt_filter pdosx_adapt_filter_sel     /* functions: input.c's static tables name them */
#define pdos_adapt_note pdosx_adapt_note_sel
#define pdos_pend_release pdosx_pend_release_sel
#define pdos_seq_autocontinue_release (pdosx_cur->seq_autocontinue_release)
#define pdos_profile_handoff (pdosx_cur->profile_handoff)
#define pdos_reskin_diag (pdosx_cur->reskin_diag)
#define pdos_reskin_diag2 (pdosx_cur->reskin_diag2)
#define pdos_reskin_a_rects_drop (pdosx_cur->reskin_a_rects_drop)
#define pdos_reskin_bar (pdosx_cur->reskin_bar)
#define pdos_reskin_bar_ext (pdosx_cur->reskin_bar_ext)
#define pdos_reskin_hidden_wnds (pdosx_cur->reskin_hidden_wnds)
#define pdos_reskin_popup_hidden (pdosx_cur->reskin_popup_hidden)
#define pdos_compose_n_scale (pdosx_cur->compose_n_scale)
#define pdos_compose_under_want (pdosx_cur->compose_under_want)   /* PARITY-WM */
#define pdos_compose_under (pdosx_cur->compose_under)
#define pdos_slots_live (pdosx_cur->slots_live)
#define pdos_slots_pending (pdosx_cur->slots_pending)
/* every instance (the selected one's value) */
#define pdos_seq_note_press pdosx_seq_note_press_all
#define pdos_seq_set_autocontinue pdosx_seq_set_autocontinue_all
#define pdos_aplay_set_zoom_area pdosx_aplay_set_zoom_area_all
#define pdos_compose_core_present pdosx_compose_core_present_all
#define pdos_rdlg_set_unit pdosx_rdlg_set_unit_all
#define pdos_city_set_map pdosx_city_set_map_all
#define pdos_slots_open pdosx_slots_open_all
#define pdos_slots_close pdosx_slots_close_all
#define pdos_slots_input pdosx_slots_input_all
/* the map layer's instance */
#define pdos_reskin_a_rects (pdosx_map->reskin_a_rects)
#define pdos_reskin_popups_shown (pdosx_map->reskin_popups_shown)
#define pdos_r_cover_gen (pdosx_map->r_cover_gen)
#define pdos_r_covers (pdosx_map->r_covers)
#define pdos_compose_elem_remove (pdosx_map->compose_elem_remove)
#define pdos_compose_elem_set (pdosx_map->compose_elem_set)
#define pdos_compose_kind (pdosx_map->compose_kind)
#define pdos_compose_reset (pdosx_map->compose_reset)
#define pdos_ma (pdosx_map->ma)
#define pdos_play (pdosx_map->play)
#define pdos_p98_fill (pdosx_map->p98_fill)
#define pdos_put (pdosx_map->put)
#define pdos_put_row (pdosx_map->put_row)
#define pdos_recolour (pdosx_map->recolour)
#define pdos_sprite_clipped (pdosx_map->sprite_clipped)
#define pdos_ega_active (pdosx_map->ega_active)
#define pdos_line_height (pdosx_map->line_height)
#define pdos_text_shadow (pdosx_map->text_shadow)
#define pdos_text_t (pdosx_map->text_t)
#define pdos_text_width (pdosx_map->text_width)
#define pdos_truncate (pdosx_map->truncate)
#define pdos_port_init (pdosx_map->port_init)
#define pdos_surf_dirty (pdosx_map->surf_dirty)
#define pdos_surf_free (pdosx_map->surf_free)
#define pdos_surf_init (pdosx_map->surf_init)
#define pdos_surf_take_damage (pdosx_map->surf_take_damage)
#define pdos_play_rgb8 (pdosx_map->play_rgb8)
#define pdos_shadow_context (pdosx_map->shadow_context)
#define pdos_shadow_ctx (pdosx_map->shadow_ctx)
#define pdos_shadow_dropping (pdosx_map->shadow_dropping)
#define pdos_shadow_find (pdosx_map->shadow_find)
#define pdos_shadow_get (pdosx_map->shadow_get)
#define pdos_shadow_hooks (pdosx_map->shadow_hooks)
#define pdos_shadow_macros (pdosx_map->shadow_macros)
#define pdos_shadow_rule_set (pdosx_map->shadow_rule_set)
#define pdos_shadow_surf (pdosx_map->shadow_surf)
#define pdos_shadow_unexplained_rs (pdosx_map->shadow_unexplained_rs)
#define pdos_shadow_unhook (pdosx_map->shadow_unhook)
#define pdos_shadow_depth (pdosx_map->shadow_depth)
#define pdos_shape (pdosx_map->shape)
#define pdos_shapes98_civ_colour (pdosx_map->shapes98_civ_colour)
#define pdos_shapes98_store (pdosx_map->shapes98_store)
#define pdos_ub (pdosx_map->ub)
#define pdos_outline (pdosx_map->outline)

#endif /* PDOSX_ROUTE_H */
