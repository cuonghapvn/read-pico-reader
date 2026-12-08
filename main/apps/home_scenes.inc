/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 16: home styles "Giá sách" (bookshelf) and "Bàn đọc" (reading desk). Included by app_dashboard.c inside its
 * KIIKO_VI_PROFILE block after simple_preview(), so it uses that file's static helpers (label, fit, ring, featured, book_at...).
 * Layout maths is pure and host-tested in home_shelf.c / home_desk.c; this file only draws and hit-tests. Everything is drawn from
 * data already in memory (the 7 scanned books, the wave 12 cache of pinned note + streak): nothing scans the card on a redraw.
 */

// ---- shared ----
static void scene_wood(uint8_t *fb,hs_rect_t r,uint8_t tone) {
    const EpdRect b=hs_to_rect(r.x,r.y,r.w,r.h);
    ui_fill_rect_fast(b,tone,fb);
    ui_fill_rect_fast((EpdRect){r.x,r.y,r.w,2},0xd0,fb);
    ui_fill_rect_fast((EpdRect){r.x,r.y+r.h-2,r.w,2},0x30,fb);
    for(int row=0;row<(r.h-8)/8;++row)   // grain: short dashes, offset per row
        for(int x=r.x+8+(row*37)%53;x<r.x+r.w-30;x+=61)ui_fill_rect_fast((EpdRect){x,r.y+6+row*8,18+(x*7)%17,1},(uint8_t)(tone-0x38),fb);
}

// ---- Giá sách ----
static unsigned shelf_books(home_book_t *out[HSH_MAX_BOOKS],uint32_t hashes[HSH_MAX_BOOKS]) {
    unsigned n=0;
    for(int i=0;i<7&&n<HSH_MAX_BOOKS;++i) {
        home_book_t *b=book_at(i);
        if(!b->path[0])continue;
        out[n]=b;hashes[n]=hsh_hash(b->title[0]?b->title:b->path);++n;
    }
    return n;
}
// Text turned 90 degrees (reads bottom to top): draw in the landscape frame, where portrait (x, y) is (WIDTH-1-y, x).
static void scene_vtext(uint8_t *fb,int cx,int y_bottom,int px,const char *text,uint8_t gray,uint8_t bg) {
    const enum EpdRotation saved=epd_get_rotation();
    epd_set_rotation(EPD_ROT_LANDSCAPE);
    ui_text_fixed_context_aa_vc(fb,epd_rotated_display_width()-1-y_bottom,cx,px,text,text,EPD_DRAW_ALIGN_LEFT,gray,bg);
    epd_set_rotation(saved);
}
static void shelf_spine(uint8_t *fb,const hsh_spine_t *s,const home_book_t *b) {
    const EpdRect r=hs_to_rect(s->rect.x,s->rect.y,s->rect.w,s->rect.h);
    const bool dark=s->tone<0x80;
    const uint8_t ink=dark?0xff:0x10,rule=dark?0xe0:0x40;
    ui_fill_round_rect(fb,r,4,s->tone);ui_draw_round_rect(fb,r,4,0x20);
    if(s->band==0){ui_fill_rect_fast((EpdRect){r.x+3,r.y+10,r.width-6,2},rule,fb);ui_fill_rect_fast((EpdRect){r.x+3,r.y+16,r.width-6,2},rule,fb);}
    else if(s->band==1)ui_fill_rect_fast((EpdRect){r.x+3,r.y+r.height-10,r.width-6,3},rule,fb);
    else ui_fill_round_rect(fb,(EpdRect){r.x+r.width/2-8,r.y+8,16,10},2,rule);
    const int px=r.width>=70?26:22;
    char title[128];int ctx=px;
    hsh_fit_title(b->title[0]?b->title:"Sách",r.height-52,span_width,&ctx,title,sizeof(title));
    scene_vtext(fb,r.x+r.width/2,r.y+r.height-16,px,title,ink,s->tone);
}
static void shelf_plant(uint8_t *fb,hs_rect_t r) {
    const int base=r.y+r.h,cx=r.x+r.w/2;
    static const int16_t dx[5]={-30,-14,0,15,32},tip[5]={-44,-18,-4,22,40},ht[5]={78,112,134,104,70};
    for(int i=0;i<5;++i)   // pointed blades behind the pot
        epd_fill_triangle(cx+dx[i]/3-7,base-46,cx+dx[i]/3+7,base-46,cx+tip[i],base-46-ht[i],i%2?0x58:0x38,fb);
    epd_fill_triangle(cx-5,base-46,cx+5,base-46,cx-2,base-46-90,0xa0,fb);
    ui_fill_round_rect(fb,(EpdRect){cx-34,base-50,68,14},5,0x30);
    ui_fill_round_rect(fb,(EpdRect){cx-28,base-38,56,38},8,0x70);ui_draw_round_rect(fb,(EpdRect){cx-28,base-38,56,38},8,0x20);
    ui_fill_rect_fast((EpdRect){cx-20,base-26,40,2},0xb8,fb);
}
static void shelf_cat(uint8_t *fb,hs_rect_t r) {
    const int x=r.x,y=r.y,K=0x14;
    ui_fill_round_rect(fb,(EpdRect){x+34,y+24,146,50},25,K);                 // body
    ui_fill_round_rect(fb,(EpdRect){x+156,y+50,40,16},8,K);                  // tail
    epd_fill_circle(x+194,y+54,8,K,fb);
    epd_fill_circle(x+44,y+52,24,K,fb);                                      // head, chin on the board
    epd_fill_triangle(x+26,y+38,x+32,y+12,x+46,y+32,K,fb);                  // ears
    epd_fill_triangle(x+44,y+30,x+60,y+12,x+66,y+40,K,fb);
    epd_fill_triangle(x+31,y+30,x+34,y+19,x+40,y+30,0x70,fb);
    epd_draw_line(x+31,y+52,x+40,y+55,0xd8,fb);epd_draw_line(x+31,y+53,x+40,y+56,0xd8,fb);   // closed eyes
    epd_draw_line(x+50,y+55,x+59,y+52,0xd8,fb);epd_draw_line(x+50,y+56,x+59,y+53,0xd8,fb);
    epd_fill_circle(x+46,y+62,2,0x90,fb);                                    // nose
    epd_draw_line(x+78,y+30,x+160,y+30,0x48,fb);                              // back highlight
    label(fb,x+14,y-14,22,"z",EPD_DRAW_ALIGN_LEFT,0x60);label(fb,x+34,y-32,28,"Z",EPD_DRAW_ALIGN_LEFT,0x50);
}
static void render_root_shelf(uint8_t *fb) {
    home_book_t *list[HSH_MAX_BOOKS];uint32_t hashes[HSH_MAX_BOOKS];
    const unsigned n=shelf_books(list,hashes);
    hsh_layout_t L;hsh_layout(&L,hashes,(int)n);
    ui_nav_status(fb);ui_text(fb,36,91,52,"Trang chủ",EPD_DRAW_ALIGN_LEFT,false);
    const EpdRect fr=hs_to_rect(L.frame.x,L.frame.y,L.frame.w,L.frame.h);
    ui_fill_rect_fast((EpdRect){fr.x+8,fr.y+10,fr.width-16,fr.height-10},0xf0,fb);    // back panel with plank joints
    for(int x=fr.x+8+40;x<fr.x+fr.width-8;x+=84)ui_fill_rect_fast((EpdRect){x,fr.y+10,1,fr.height-10},0xe0,fb);
    ui_fill_rect_fast((EpdRect){fr.x,fr.y,8,fr.height},0x60,fb);ui_fill_rect_fast((EpdRect){fr.x+fr.width-8,fr.y,8,fr.height},0x60,fb);
    scene_wood(fb,(hs_rect_t){fr.x,fr.y,fr.width,12},0x80);
    for(int k=0;k<HSH_SHELVES;++k)scene_wood(fb,L.board[k],0x8c);
    shelf_plant(fb,L.plant);shelf_cat(fb,L.cat);
    for(int i=0;i<L.count;++i)shelf_spine(fb,&L.spine[i],list[L.index[i]]);
    if(n==0) {
        const EpdRect card=hs_to_rect(L.empty_card.x,L.empty_card.y,L.empty_card.w,L.empty_card.h);
        ui_root_card(fb,card,28);home_frame(fb,card,28);
        ui_draw_icon(fb,342,card.y+44,56,UI_ICON_BOOK_OPEN,0x90);
        label_on(fb,342,card.y+100,34,"Chưa đọc sách nào",EPD_DRAW_ALIGN_CENTER,0x20,0xff);
        label_on(fb,342,card.y+134,22,"Mở kệ sách để chọn quyển đầu tiên",EPD_DRAW_ALIGN_CENTER,0x60,0xff);
        const EpdRect btn=hs_to_rect(L.empty_btn.x,L.empty_btn.y,L.empty_btn.w,L.empty_btn.h);
        ui_fill_round_rect(fb,btn,20,0x20);
        label(fb,btn.x+btn.width/2,btn.y+btn.height/2,28,"Tới kệ sách",EPD_DRAW_ALIGN_CENTER,0xff);
    } else label(fb,342,1042,20,"Chạm gáy sách để đọc · giữ để đổi kiểu",EPD_DRAW_ALIGN_CENTER,0x70);
    ui_nav_draw(fb,0);
}
static void shelf_preview(uint8_t *fb,EpdRect b) {
    ui_fill_round_rect(fb,b,20,0xf4);ui_draw_control_frame(fb,b,20,0x90);
    static const uint8_t tone[3][5]={{0x30,0x78,0xa0,0x50,0x90},{0x68,0x28,0x98,0x58,0xb0},{0x40,0x88,0x30,0xa8,0x60}};
    for(int k=0;k<3;++k) {
        const int base=b.y+142+k*136;
        int x=b.x+34;
        for(int i=0;i<5;++i){const int w=26+(i*7+k*5)%14,h=70+((i*29+k*17)%38);ui_fill_round_rect(fb,(EpdRect){x,base-h,w,h},3,tone[k][i]);ui_draw_round_rect(fb,(EpdRect){x,base-h,w,h},3,0x20);x+=w+4;}
        ui_fill_rect_fast((EpdRect){b.x+22,base,b.width-44,10},0x8c,fb);
    }
    epd_fill_triangle(b.x+b.width-60,b.y+96,b.x+b.width-44,b.y+96,b.x+b.width-52,b.y+40,0x40,fb);
    epd_fill_triangle(b.x+b.width-72,b.y+96,b.x+b.width-60,b.y+96,b.x+b.width-76,b.y+56,0x58,fb);
    ui_fill_round_rect(fb,(EpdRect){b.x+b.width-72,b.y+96,40,26,},4,0x70);
    ui_fill_round_rect(fb,(EpdRect){b.x+b.width-110,b.y+b.height-86,76,24},12,0x14);   // the sleeping cat
    epd_fill_circle(b.x+b.width-106,b.y+b.height-76,12,0x14,fb);
}
static EpdRect shelf_control(int x,int y) {
    home_book_t *list[HSH_MAX_BOOKS];uint32_t hashes[HSH_MAX_BOOKS];
    const unsigned n=shelf_books(list,hashes);
    hsh_layout_t L;hsh_layout(&L,hashes,(int)n);
    if(!n){if(hs_rect_hit(&L.empty_btn,x,y))return hs_to_rect(L.empty_btn.x,L.empty_btn.y,L.empty_btn.w,L.empty_btn.h);return(EpdRect){0};}
    for(int i=0;i<L.count;++i)if(hs_rect_hit(&L.spine[i].rect,x,y))return hs_to_rect(L.spine[i].rect.x,L.spine[i].rect.y,L.spine[i].rect.w,L.spine[i].rect.h);
    return(EpdRect){0};
}
static app_redraw_t shelf_tap(app_ctx_t *ctx,int x,int y,bool restore) {
    int tab=ui_nav_hit(x,y);if(tab>=0){ui_nav_request(ctx,tab);return APP_REDRAW_NONE;}
    home_book_t *list[HSH_MAX_BOOKS];uint32_t hashes[HSH_MAX_BOOKS];
    const unsigned n=shelf_books(list,hashes);
    hsh_layout_t L;hsh_layout(&L,hashes,(int)n);
    if(!n){if(hs_rect_hit(&L.empty_btn,x,y)){ui_nav_request(ctx,1);return APP_REDRAW_NONE;}}
    else {
        const int hit_book=hsh_hit(&L,x,y);
        if(hit_book>=0&&app_book_request_open_from_home(list[hit_book]->path)) {
#if KIIKO_BOARD_METALIO47
            (void)metalio_haptic_click();
#endif
            ui_nav_request(ctx,1);return APP_REDRAW_NONE;
        }
    }
    if(restore){s_area=control_feedback_area(s_pressed);return APP_REDRAW_AREA;}
    return APP_REDRAW_NONE;
}

// ---- Bàn đọc ----
static void desk_clock_draw(uint8_t *fb) {
    hd_layout_t L;hd_layout(&L);
    const EpdRect c=hs_to_rect(L.clock.x,L.clock.y,L.clock.w,L.clock.h);
    ui_root_card(fb,c,28);home_frame(fb,c,28);
    char t[32],d[48],lunar[32]={0};
    if(s_reading_days_valid) {
        hd_fmt_time(s_date.tm_hour,s_date.tm_min,t,sizeof(t));
        hd_fmt_date(s_date.tm_wday,s_date.tm_mday,s_date.tm_mon+1,d,sizeof(d));
        lunar_date_t ld=lunar_vi_from_solar(s_date.tm_mday,s_date.tm_mon+1,s_date.tm_year+1900);
        if(ld.day)lunar_vi_short(&ld,lunar,sizeof(lunar));
    } else {snprintf(t,sizeof(t),"--:--");snprintf(d,sizeof(d),"Chưa đặt giờ");}
    label(fb,c.x+c.width/2,c.y+54,fit_px(t,80,c.width-40,40),t,EPD_DRAW_ALIGN_CENTER,0x10);
    label(fb,c.x+c.width/2,c.y+108,fit_px(d,28,c.width-32,20),d,EPD_DRAW_ALIGN_CENTER,0x30);
    if(lunar[0])label(fb,c.x+c.width/2,c.y+134,22,lunar,EPD_DRAW_ALIGN_CENTER,0x70);
}
static void desk_lamp(uint8_t *fb,hs_rect_t r) {
    ui_fill_round_rect(fb,(EpdRect){r.x+70,r.y+r.h-14,70,14},7,0x30);
    for(int k=0;k<4;++k)epd_draw_line(r.x+104+k,r.y+r.h-14,r.x+104+k,r.y+60,0x30,fb);                // pole
    for(int k=0;k<4;++k)epd_draw_line(r.x+104,r.y+60+k,r.x+58,r.y+34+k,0x30,fb);                      // arm
    epd_fill_circle(r.x+104,r.y+62,6,0x50,fb);
    epd_fill_triangle(r.x+20,r.y+60,r.x+50,r.y+10,r.x+84,r.y+30,0x20,fb);                            // shade
    epd_fill_triangle(r.x+20,r.y+60,r.x+84,r.y+30,r.x+88,r.y+62,0x44,fb);
    epd_fill_circle(r.x+54,r.y+66,6,0xff,fb);
}
static void desk_cup(uint8_t *fb,hs_rect_t r) {
    ui_fill_round_rect(fb,(EpdRect){r.x+8,r.y+20,54,r.h-20},9,0xe8);ui_draw_control_frame(fb,(EpdRect){r.x+8,r.y+20,54,r.h-20},9,0x30);
    ui_fill_round_rect(fb,(EpdRect){r.x+13,r.y+24,44,8},4,0x58);
    circle_frame(fb,r.x+66,r.y+48,13);
    for(int i=0;i<2;++i){const int sx=r.x+24+i*20;epd_draw_line(sx,r.y+14,sx+5,r.y+4,0x90,fb);epd_draw_line(sx+5,r.y+4,sx,r.y-6,0x90,fb);}   // steam
}
static void render_root_desk(uint8_t *fb) {
    hd_layout_t L;hd_layout(&L);
    char value[96];
    ui_nav_status(fb);ui_text(fb,36,91,52,"Trang chủ",EPD_DRAW_ALIGN_LEFT,false);
    // desk first, so the objects standing on it overdraw its top edge
    scene_wood(fb,L.desk_top,0x90);
    const EpdRect apron=hs_to_rect(44,L.desk_top.y+L.desk_top.h,596,1006-(L.desk_top.y+L.desk_top.h));
    ui_fill_rect_fast(apron,0xe4,fb);ui_draw_control_frame(fb,apron,0,0x40);
    for(int i=0;i<2;++i){
        const EpdRect d=hs_to_rect(L.drawer[i].x,L.drawer[i].y,L.drawer[i].w,L.drawer[i].h);
        ui_fill_round_rect(fb,d,10,0xf4);ui_draw_control_frame(fb,d,10,0x60);
        epd_fill_circle(d.x+d.width/2,d.y+d.height/2,9,0x50,fb);epd_fill_circle(d.x+d.width/2,d.y+d.height/2,4,0xe0,fb);
    }
    desk_lamp(fb,L.lamp);desk_cup(fb,L.cup);
    // the book
    home_book_t *b=featured();
    if(hs_state(b->path[0]!=0)==0) {
        const int lift=s_press_pending&&s_pressed.width==L.book.w?4:0;
        draw_cover(fb,b,hs_to_rect(L.cover.x,L.cover.y-lift,L.cover.w,L.cover.h));
        text_span_t sp[2];bool cut=false;int px=28;
        int n=hs_fit_lines(b->title,L.title.w,2,span_width,&px,sp,&cut);
        for(int i=0;i<n;++i){char line[200];span_line(line,sizeof(line),b->title,sp[i],cut&&i==n-1,px,L.title.w);label_on(fb,L.title.x,L.title.y+19+i*38,px,line,EPD_DRAW_ALIGN_LEFT,0x10,0xff);}
        if(b->author[0]){char author[128];snprintf(author,sizeof(author),"%s",b->author);fit(author,22,L.author.w);label_on(fb,L.author.x,L.author.y+15,22,author,EPD_DRAW_ALIGN_LEFT,0x50,0xff);}
        unsigned pct=b->has_progress?b->progress.pct:0;if(pct>100)pct=100;
        snprintf(value,sizeof(value),"Đã đọc %u%%",pct);
        label_on(fb,L.percent.x,L.percent.y+15,24,value,EPD_DRAW_ALIGN_LEFT,0x20,0xff);
        EpdRect track=hs_to_rect(L.bar.x,L.bar.y,L.bar.w,L.bar.h);ui_fill_round_rect(fb,track,3,0xcc);
        track.width=L.bar.w*pct/100;if(track.width>=6)ui_fill_round_rect(fb,track,3,0x30);
        const EpdRect cta=hs_to_rect(L.cta.x,L.cta.y,L.cta.w,L.cta.h);ui_fill_round_rect(fb,cta,28,0x20);
        label(fb,cta.x+cta.width/2-12,cta.y+cta.height/2,26,"Đọc tiếp",EPD_DRAW_ALIGN_CENTER,0xff);
        ui_draw_icon(fb,cta.x+cta.width/2+58,cta.y+cta.height/2,22,UI_ICON_CHEVRON_RIGHT,0xff);
    } else {
        const EpdRect card=hs_to_rect(L.book.x,L.book.y,L.book.w,330);
        ui_root_card(fb,card,28);home_frame(fb,card,28);
        ui_draw_icon(fb,card.x+card.width/2,card.y+84,64,UI_ICON_BOOK_OPEN,0x90);
        label_on(fb,card.x+card.width/2,card.y+170,fit_px("Chưa đọc sách nào",30,card.width-24,22),"Chưa đọc sách nào",EPD_DRAW_ALIGN_CENTER,0x20,0xff);
        label_on(fb,card.x+card.width/2,card.y+206,20,"Mở kệ sách để bắt đầu",EPD_DRAW_ALIGN_CENTER,0x60,0xff);
        const EpdRect btn=hs_to_rect(L.empty_btn.x,L.empty_btn.y,L.empty_btn.w,L.empty_btn.h);
        ui_fill_round_rect(fb,btn,20,0x20);
        label(fb,btn.x+btn.width/2,btn.y+btn.height/2,28,"Tới kệ sách",EPD_DRAW_ALIGN_CENTER,0xff);
    }
    desk_clock_draw(fb);
    // today against the daily goal (same goal as the "Đơn giản" style)
    const EpdRect st=hs_to_rect(L.stats.x,L.stats.y,L.stats.w,L.stats.h);
    ui_root_card(fb,st,24);home_frame(fb,st,24);
    unsigned seconds=today_seconds();if(s_hs_today>seconds)seconds=s_hs_today;
    unsigned goal=app_settings_home_goal_minutes();
    const int rcx=L.ring.x+L.ring.w/2,rcy=L.ring.y+L.ring.h/2;
    ring(fb,rcx,rcy,34,8,seconds,goal*60);
    snprintf(value,sizeof(value),"%d%%",hs_goal_pct(seconds,goal));label(fb,rcx,rcy,18,value,EPD_DRAW_ALIGN_CENTER,0x20);
    label(fb,st.x+94,st.y+24,22,"Đọc hôm nay",EPD_DRAW_ALIGN_LEFT,0x60);
    snprintf(value,sizeof(value),"%u / %u phút",seconds/60,goal);
    label(fb,st.x+94,st.y+56,fit_px(value,32,st.width-110,22),value,EPD_DRAW_ALIGN_LEFT,0x20);
    snprintf(value,sizeof(value),"Chuỗi %d ngày",s_hs_streak);
    label(fb,st.x+94,st.y+82,fit_px(value,20,st.width-110,16),value,EPD_DRAW_ALIGN_LEFT,0x70);
    // sticky note (pinned note/quote of wave 7b); tap = Ghi chú
    const EpdRect nt=hs_to_rect(L.note.x,L.note.y,L.note.w,L.note.h);
    ui_fill_round_rect(fb,nt,6,0xe6);ui_draw_control_frame(fb,nt,6,0x90);
    epd_fill_triangle(nt.x+nt.width-30,nt.y+nt.height-1,nt.x+nt.width-1,nt.y+nt.height-30,nt.x+nt.width-30,nt.y+nt.height-30,0xb0,fb);
    ui_fill_round_rect(fb,(EpdRect){nt.x+nt.width/2-38,nt.y-10,76,22},3,0xc0);
    if(s_hs_quote_valid) {
        text_span_t sp[HOME_SIMPLE_MAX_QUOTE_LINES];bool cut=false;int px=22;
        int n=hs_fit_lines(s_hs_quote,nt.width-40,HOME_SIMPLE_MAX_QUOTE_LINES,span_width,&px,sp,&cut);
        for(int i=0;i<n;++i){char line[200];span_line(line,sizeof(line),s_hs_quote,sp[i],cut&&i==n-1,px,nt.width-40);label_on(fb,nt.x+20,nt.y+38+i*31,px,line,EPD_DRAW_ALIGN_LEFT,0x20,0xe6);}
        if(s_hs_meta[0]){char meta[112];snprintf(meta,sizeof(meta),"%s",s_hs_meta);fit(meta,18,nt.width-80);label_on(fb,nt.x+nt.width-42,nt.y+nt.height-20,18,meta,EPD_DRAW_ALIGN_RIGHT,0x60,0xe6);}
    } else {
        label_on(fb,nt.x+nt.width/2,nt.y+nt.height/2-14,22,"Chưa ghim ghi chú",EPD_DRAW_ALIGN_CENTER,0x50,0xe6);
        label_on(fb,nt.x+nt.width/2,nt.y+nt.height/2+16,20,"Chạm để mở Ghi chú",EPD_DRAW_ALIGN_CENTER,0x80,0xe6);
    }
    ui_nav_draw(fb,0);
}
static void desk_preview(uint8_t *fb,EpdRect b) {
    ui_fill_round_rect(fb,b,20,0xf4);ui_draw_control_frame(fb,b,20,0x90);
    ui_fill_round_rect(fb,(EpdRect){b.x+26,b.y+28,150,206},6,0xb0);ui_draw_round_rect(fb,(EpdRect){b.x+26,b.y+28,150,206},6,0x30);
    ui_fill_round_rect(fb,(EpdRect){b.x+26,b.y+248,130,10},4,0x40);ui_fill_round_rect(fb,(EpdRect){b.x+26,b.y+268,90,8},4,0x90);
    EpdRect c={b.x+196,b.y+28,b.width-222,100};ui_fill_round_rect(fb,c,14,0xff);ui_draw_control_frame(fb,c,14,0x90);
    ui_fill_round_rect(fb,(EpdRect){c.x+24,c.y+22,c.width-48,26},6,0x30);ui_fill_round_rect(fb,(EpdRect){c.x+44,c.y+62,c.width-88,10},4,0x90);ui_fill_round_rect(fb,(EpdRect){c.x+60,c.y+78,c.width-120,8},3,0xb0);
    EpdRect s={c.x,b.y+142,c.width,62};ui_fill_round_rect(fb,s,12,0xff);ui_draw_control_frame(fb,s,12,0x90);
    epd_fill_circle(s.x+30,s.y+31,18,0x30,fb);epd_fill_circle(s.x+30,s.y+31,10,0xff,fb);ui_fill_round_rect(fb,(EpdRect){s.x+60,s.y+16,s.width-80,10},4,0x60);ui_fill_round_rect(fb,(EpdRect){s.x+60,s.y+36,s.width-110,10},4,0xa0);
    EpdRect n={c.x,b.y+218,c.width,80};ui_fill_round_rect(fb,n,4,0xe6);ui_draw_control_frame(fb,n,4,0x90);ui_fill_round_rect(fb,(EpdRect){n.x+n.width/2-24,n.y-6,48,14},2,0xc0);
    ui_fill_round_rect(fb,(EpdRect){n.x+14,n.y+22,n.width-28,8},3,0x80);ui_fill_round_rect(fb,(EpdRect){n.x+14,n.y+40,n.width-44,8},3,0x80);ui_fill_round_rect(fb,(EpdRect){n.x+14,n.y+58,n.width-70,8},3,0x80);
    scene_wood(fb,(hs_rect_t){b.x+14,b.y+336,b.width-28,18},0x90);
    ui_fill_rect_fast((EpdRect){b.x+14,b.y+354,b.width-28,b.height-354-14},0xe4,fb);
    ui_fill_round_rect(fb,(EpdRect){b.x+30,b.y+300,34,36},6,0xe8);ui_draw_round_rect(fb,(EpdRect){b.x+30,b.y+300,34,36},6,0x30);
    epd_fill_triangle(b.x+b.width-100,b.y+322,b.x+b.width-76,b.y+304,b.x+b.width-54,b.y+318,0x20,fb);   // lamp
    ui_fill_rect_fast((EpdRect){b.x+b.width-72,b.y+316,3,18},0x30,fb);
    ui_fill_round_rect(fb,(EpdRect){b.x+b.width-90,b.y+328,36,8},4,0x30);
    for(int i=0;i<2;++i)ui_draw_round_rect(fb,(EpdRect){b.x+34+i*(b.width/2-14),b.y+372,b.width/2-60,56},8,0x60);
}
static EpdRect desk_control(int x,int y) {
    hd_layout_t L;hd_layout(&L);
    const bool has=featured()->path[0]!=0;
    if(has&&hs_rect_hit(&L.book,x,y))return hs_to_rect(L.book.x,L.book.y,L.book.w,L.book.h);
    if(has&&hs_rect_hit(&L.cta,x,y))return hs_to_rect(L.cta.x,L.cta.y,L.cta.w,L.cta.h);
    if(!has&&hs_rect_hit(&L.empty_btn,x,y))return hs_to_rect(L.empty_btn.x,L.empty_btn.y,L.empty_btn.w,L.empty_btn.h);
    if(hs_rect_hit(&L.stats,x,y))return hs_to_rect(L.stats.x,L.stats.y,L.stats.w,L.stats.h);
    if(hs_rect_hit(&L.note,x,y))return hs_to_rect(L.note.x,L.note.y,L.note.w,L.note.h);
    return(EpdRect){0};
}
static app_redraw_t desk_tap(app_ctx_t *ctx,int x,int y,bool restore) {
    extern const app_desc_t app_fun;
    int tab=ui_nav_hit(x,y);if(tab>=0){ui_nav_request(ctx,tab);return APP_REDRAW_NONE;}
    hd_layout_t L;hd_layout(&L);
    home_book_t *b=featured();
    if(hs_state(b->path[0]!=0)==0) {
        if((hs_rect_hit(&L.book,x,y)||hs_rect_hit(&L.cta,x,y))&&app_book_request_open_from_home(b->path)) {
#if KIIKO_BOARD_METALIO47
            (void)metalio_haptic_click();
#endif
            ui_nav_request(ctx,1);return APP_REDRAW_NONE;
        }
    } else if(hs_rect_hit(&L.empty_btn,x,y)){ui_nav_request(ctx,1);return APP_REDRAW_NONE;}
    if(hs_rect_hit(&L.stats,x,y)){refresh_days();s_goal_draft=app_settings_home_goal_minutes();s_view=HOME_GOAL;s_save_error=false;return APP_REDRAW_PAGE;}
    if(hs_rect_hit(&L.note,x,y)){extern void app_fun_open_notes(void);app_fun_open_notes();ctx->request_app=&app_fun;return APP_REDRAW_NONE;}
    if(restore){s_area=control_feedback_area(s_pressed);return APP_REDRAW_AREA;}
    return APP_REDRAW_NONE;
}
