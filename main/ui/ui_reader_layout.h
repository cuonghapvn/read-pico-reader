/* SPDX-License-Identifier: LicenseRef-Kiikoread-Personal-Study-1.0
 * 中文：标准显示状态栏、返回/书名/收藏及底部工具栏；非沉浸全屏只保留状态及章节进度，沉浸全屏保留铺屏细线。
 * English: Standard shows status, Back/title/Favorite/Fullscreen and bottom tools; nonimmersive fullscreen retains status/chapter progress and immersive fullscreen retains a thin line.
 */
#pragma once
#include <stdbool.h>
#include "epdiy.h"
#ifdef KIIKO_VI_PROFILE
#include "vi_prefs.h"
#include "reader_rotate.h"
#endif
enum { UI_READER_STANDARD_TOP=176, UI_READER_STANDARD_HEADER_HEIGHT=152, UI_READER_STANDARD_BOTTOM=1048,
       UI_READER_METADATA_TOP=80, UI_READER_METADATA_BOTTOM=1168,
       UI_READER_FULLSCREEN_TOP=0, UI_READER_FULLSCREEN_BOTTOM=1204,
       UI_READER_FOOTER_TEXT_Y=1180, UI_READER_FOOTER_TEXT_PX=21,
       UI_READER_HEADER_TEXT_PX=25, UI_READER_TOOLS_TOP=1096 };
#ifdef KIIKO_VI_PROFILE
// wave 21: the reader may run in a landscape frame (1216x684); it then always uses the immersive layout (no header, no
// tool bar, a 12 px progress strip). Portrait values are the originals below.
static inline bool ui_reader_landscape(void){return epd_rotated_display_width()!=RR_PORTRAIT_W;}
#endif
static inline EpdRect ui_reader_area(bool fullscreen,bool immersive) {
#ifdef KIIKO_VI_PROFILE
    if(ui_reader_landscape())return (EpdRect){0,0,epd_rotated_display_width(),epd_rotated_display_height()-12};
#endif
    int top=!fullscreen?UI_READER_STANDARD_TOP:immersive?UI_READER_FULLSCREEN_TOP:UI_READER_METADATA_TOP;
    int bottom=!fullscreen?UI_READER_STANDARD_BOTTOM:immersive?UI_READER_FULLSCREEN_BOTTOM:UI_READER_METADATA_BOTTOM;
    return (EpdRect){0,top,684,bottom-top};
}
#ifdef KIIKO_VI_PROFILE
enum { UI_READER_FRAME_TOP=164, UI_READER_FRAME_BOTTOM=1042 };
#endif
static inline EpdRect ui_reader_body(bool fullscreen,bool immersive,int margin,int margin_y) {
    // 工具栏及题头悬浮在正文上；显隐只改变可见/刷新范围，不改变排版。
    // Header/tools overlay the body; visibility changes the paint crop, never pagination.
    (void)fullscreen;
    EpdRect r=ui_reader_area(true,immersive);
    // 带状态栏时顶部只留4px，底部16px；沉浸仍上下各16px，续页余量保持均分。
    // Keep4px below status chrome and16px above the footer; immersive insets stay16px with balanced continuation slack.
    const int top_inset=immersive?16:4;
    r.y+=top_inset;r.height-=top_inset+16;
#ifdef KIIKO_VI_PROFILE
    // wave 9b: with the paper-edge frame on, the page is a fixed sheet between the standard header and footer
    // (UI_READER_FRAME_TOP..BOTTOM), the same in every mode, so no line is ever hidden under chrome or cut by the
    // border. Off (inset 0) = the layout below, unchanged.
    // wave 21: styles + landscape geometry live in reader_rotate.c (portrait paper edge = the 9b numbers).
    if (ui_reader_landscape() || vi_page_frame_inset()) {
        const rr_rect_t b=rr_body(ui_reader_landscape()?RR_LAND_A:RR_PORTRAIT,vi_page_frame_style(),margin,margin_y);
        return (EpdRect){b.x,b.y,b.w,b.h};
    }
    return (EpdRect){margin, r.y + margin_y, 684 - 2 * margin, r.height - 2 * margin_y};
#else
    return (EpdRect){margin, r.y + margin_y, 684 - 2 * margin, r.height - 2 * margin_y};
#endif
}
static inline EpdRect ui_reader_header(void){return (EpdRect){0,0,684,UI_READER_METADATA_TOP};}
static inline EpdRect ui_reader_back_control(void){return (EpdRect){32,80,64,64};}
static inline EpdRect ui_reader_favorite_control(void){return (EpdRect){520,80,64,70};}
static inline EpdRect ui_reader_fullscreen_control(void){return (EpdRect){588,80,64,70};}
static inline EpdRect ui_reader_footer(void){return (EpdRect){0,1168,684,48};}
static inline EpdRect ui_reader_progress(void){return (EpdRect){18,1194,648,6};}
#ifdef KIIKO_VI_PROFILE
static inline EpdRect ui_reader_fullscreen_footer(void){const int w=epd_rotated_display_width(),h=epd_rotated_display_height();return (EpdRect){0,h-12,w,12};}
static inline EpdRect ui_reader_fullscreen_progress(void){const int w=epd_rotated_display_width(),h=epd_rotated_display_height();return (EpdRect){36,h-9,w-72,3};}
#else
static inline EpdRect ui_reader_fullscreen_footer(void){return (EpdRect){0,1204,684,12};}
static inline EpdRect ui_reader_fullscreen_progress(void){return (EpdRect){36,1207,612,3};}
#endif
static inline EpdRect ui_reader_footer_for(bool fullscreen,bool immersive){return !fullscreen?(EpdRect){0,UI_READER_STANDARD_BOTTOM,684,48}:immersive?ui_reader_fullscreen_footer():ui_reader_footer();}
_Static_assert(UI_READER_METADATA_BOTTOM+48==1216,"Reader metadata stays on screen");
_Static_assert(UI_READER_FULLSCREEN_BOTTOM+12==1216,"Fullscreen keeps only the release progress strip");

_Static_assert(UI_READER_STANDARD_BOTTOM+48==UI_READER_TOOLS_TOP,"Standard metadata fits above the tools");

_Static_assert(UI_READER_STANDARD_HEADER_HEIGHT<UI_READER_STANDARD_TOP,"Chrome fill ends at the divider without moving the reader crop");
