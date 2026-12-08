/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 22: home style "Tự chọn". Included by app_dashboard.c inside its KIIKO_VI_PROFILE block after home_scenes.inc, so it uses
 * that file's static helpers (label, label_on, fit_px, span_line, ring, draw_cover, featured, book_at, s_date...). Layout/state maths is
 * pure and host-tested in home_custom.c; this file draws, caches the data of the visible blocks ON ENTER (custom_refresh_cache: one read
 * of each source, nothing scans the card on a redraw) and handles touch. Every block has a small and a large rendering (hc_size_class).
 */
#include "home_custom_store.h"
#include "fun_store.h"
#include "habit.h"
#include "todo.h"
#include "pomodoro.h"
#include "read_pico_pmu.h"
#include "read_pico_transfer.h"

static bool hc_hit(EpdRect r,int x,int y){return x>=r.x&&y>=r.y&&x<r.x+r.width&&y<r.y+r.height;}
/* ---- cached data of the visible blocks ---- */
/* shortcut: magic/version duplicated from app_fun_tools.c (private there); a change there makes these two blocks show "chưa có" until updated. */
#define HC_HABIT_MAGIC 0x48414231u
#define HC_TODO_MAGIC 0x544F4431u
extern pomo_t g_fun_pomo;
extern void fun_pomodoro_load(void);
extern int64_t fun_now(void);
static struct {
    bool dok;                       /* date known (s_date valid) */
    int32_t today;                  /* day number of s_date */
    uint16_t week[7]; bool future[7]; int record;
    char quote[200], qmeta[100]; bool has_quote;
    habit_list_t habits; bool has_habits; int habits_done;
    char todo[5][48]; int todo_n, todo_open;
    int32_t cd_day; char cd_label[HC_CD_MAX + 1]; bool cd_ok;
    int books_total, books_done, books_recent;
} s_hc;
static hc_state_t s_hc_edit;          /* working copy while a picker/editor is open */
static int s_hc_cell;                 /* cell being edited */
static int s_hc_page;                 /* block picker page */
static EpdRect s_hc_minute_dirty;

static bool hc_uses(int block) {
    const hc_state_t *st=home_custom_get();
    for(int i=0;i<hc_layout_cells(st->layout);++i)if(st->block[i]==block)return true;
    return false;
}
static void custom_refresh_cache(void) {
    const hc_state_t *st=home_custom_get();
    memset(&s_hc,0,sizeof(s_hc));
    s_hc.dok=date_now(&s_date);
    s_hc.today=s_hc.dok?hc_days_from_civil(s_date.tm_year+1900,s_date.tm_mon+1,s_date.tm_mday):0;
    if(hc_uses(HCB_CALENDAR)||hc_uses(HCB_TODAY))refresh_days();
    if(hc_uses(HCB_WEEK)||hc_uses(HCB_STREAK)) {
        int32_t d=streak_data_today();
        if(d!=INT32_MIN){const streak_log_t *l=streak_data();streak_week(l,d,s_hc.week,s_hc.future);s_hc.record=streak_record(l,d);}
    }
    if(hc_uses(HCB_QUOTE)) {
        note_list_t q;note_list_init(&q,NOTES_KIND_QUOTE);
        if(note_list_load(&q,NOTES_DIR,"quotes")&&q.count>0) {
            const note_item_t *it=q.items[(unsigned)(fun_now()/60+s_hc.today)%q.count];   /* one pick per visit to Home */
            if(it&&it->text){copy_title(s_hc.quote,sizeof(s_hc.quote),it->text);snprintf(s_hc.qmeta,sizeof(s_hc.qmeta),"%s%s%s",it->author?it->author:"",it->author&&it->author[0]&&it->title&&it->title[0]?" · ":"",it->title?it->title:"");s_hc.has_quote=true;}
        }
        note_list_free(&q);
    }
    if(hc_uses(HCB_HABITS)) {
        s_hc.has_habits=fun_store_load("habits",HC_HABIT_MAGIC,1,&s_hc.habits,sizeof(s_hc.habits));
        if(s_hc.has_habits)habit_sanitize(&s_hc.habits);
        if(s_hc.has_habits&&s_hc.dok){habit_sync(&s_hc.habits,s_hc.today);for(int i=0;i<s_hc.habits.count;++i)if(habit_done(&s_hc.habits,i,s_hc.today,s_hc.today))++s_hc.habits_done;}
    }
    if(hc_uses(HCB_TODO)) {
        todo_list_t t;
        if(fun_store_load("todo",HC_TODO_MAGIC,1,&t,sizeof(t))) {
            todo_sanitize(&t);
            s_hc.todo_open=todo_open_count(&t);
            for(int i=0;i<t.count&&s_hc.todo_n<5;++i)if(!t.items[i].done)snprintf(s_hc.todo[s_hc.todo_n++],sizeof(s_hc.todo[0]),"%s",t.items[i].text);
        }
    }
    if(hc_uses(HCB_POMO))fun_pomodoro_load();
    if(hc_uses(HCB_COUNTDOWN))s_hc.cd_ok=s_hc.dok&&hc_parse_countdown(st->cd,s_hc.today,&s_hc.cd_day,s_hc.cd_label,sizeof(s_hc.cd_label));
    if(hc_uses(HCB_BOOKSTATS)) {
        for(int i=0;i<7;++i){const home_book_t *b=book_at(i);if(!b->path[0])continue;++s_hc.books_recent;if(b->has_progress&&b->progress.pct>=100)++s_hc.books_done;}
    }
}

/* ---- frames ---- */
typedef struct { EpdRect box, c; uint8_t bg; bool large; } hcx_t;
static const char *hc_title(int block) {
    return hc_block_is_shortcut(block)||block==HCB_EMPTY||block==HCB_CONTINUE||block==HCB_MESSAGE?"":hc_block_name(block);
}
static hcx_t hc_open(uint8_t *fb,hs_rect_t r,int frame,int block) {
    hcx_t X={.box={r.x,r.y,r.w,r.h},.large=hc_size_class(r.w,r.h)==HC_LARGE};
    const char *title=hc_title(block);
    ui_fill_rect_fast(X.box,UI_ROOT_GRAY,fb);
    if(frame==1){ui_root_card(fb,X.box,20);X.bg=0xff;}
    else {X.bg=UI_ROOT_GRAY;if(frame==2){ui_draw_round_rect(fb,X.box,16,0x58);}}
    const int pad=frame==1?14:frame==2?12:4;
    if(title[0]) {
        char t[64];snprintf(t,sizeof(t),"%s",title);fit(t,20,X.box.width-2*pad);
        label_on(fb,X.box.x+pad+(frame==2?2:0),X.box.y+(frame==1?26:20),20,t,EPD_DRAW_ALIGN_LEFT,0x58,X.bg);
        if(frame==0)ui_fill_rect_fast((EpdRect){X.box.x+pad,X.box.y+36,X.box.width-2*pad,2},0x70,fb);
        const int top=frame==0?44:frame==1?46:40;
        X.c=(EpdRect){X.box.x+pad,X.box.y+top,X.box.width-2*pad,X.box.height-top-pad};
    } else X.c=(EpdRect){X.box.x+pad+4,X.box.y+pad+4,X.box.width-2*pad-8,X.box.height-2*pad-8};
    return X;
}

/* ---- text helpers ---- */
static int hc_wrap(uint8_t *fb,uint8_t bg,int x,int y,int w,int maxl,int px,int lh,uint8_t gray,const char *text,enum EpdFontFlags al) {
    if(maxl<1||w<px)return 0;
    if(maxl>6)maxl=6;
    text_span_t sp[6];bool cut=false;int p=px;
    const int n=hs_fit_lines(text,w,maxl,span_width,&p,sp,&cut);
    for(int i=0;i<n;++i){char line[200];span_line(line,sizeof(line),text,sp[i],cut&&i==n-1,px,w);label_on(fb,al==EPD_DRAW_ALIGN_CENTER?x+w/2:x,y+i*lh,px,line,al,gray,bg);}
    return n;
}
static void hc_center(uint8_t *fb,const hcx_t *X,int y,int px,int minpx,const char *s,uint8_t gray) {
    char t[96];snprintf(t,sizeof(t),"%s",s);
    label_on(fb,X->c.x+X->c.width/2,y,fit_px(t,px,X->c.width,minpx),t,EPD_DRAW_ALIGN_CENTER,gray,X->bg);
}
static void hc_hint(uint8_t *fb,const hcx_t *X,const char *a,const char *b) {
    hc_center(fb,X,X->c.y+X->c.height/2-(b?16:0),X->large?26:22,16,a,0x40);
    if(b)hc_center(fb,X,X->c.y+X->c.height/2+18,X->large?22:18,14,b,0x70);
}
static void hc_bar(uint8_t *fb,int x,int y,int w,int h,int pct) {
    EpdRect t={x,y,w,h};ui_fill_round_rect(fb,t,h/2,0xcc);
    t.width=w*pct/100;if(t.width>=h)ui_fill_round_rect(fb,t,h/2,0x30);
}
static const char *const HC_WD[7]={"Chủ nhật","Thứ Hai","Thứ Ba","Thứ Tư","Thứ Năm","Thứ Sáu","Thứ Bảy"};

/* ---- blocks ---- */
static bool hcb_cover_rects(EpdRect c,EpdRect *cover,EpdRect *text) {   /* wide: cover left, text right; narrow: cover top, text below */
    const bool wide=c.width>=330;
    if(wide){
        int w=c.width*38/100,h=w*100/72;if(h>c.height){h=c.height;w=h*72/100;}
        *cover=(EpdRect){c.x,c.y+(c.height-h)/2,w,h};*text=(EpdRect){c.x+w+16,c.y,c.width-w-16,c.height};
    } else {
        int h=c.height*52/100,w=h*72/100;if(w>c.width){w=c.width;h=w*100/72;}
        *cover=(EpdRect){c.x+(c.width-w)/2,c.y,w,h};*text=(EpdRect){c.x,c.y+h+10,c.width,c.height-h-10};
    }
    return wide;
}
static void hcb_book(uint8_t *fb,const hcx_t *X) {
    home_book_t *b=featured();
    if(!b->path[0]){ui_draw_icon(fb,X->c.x+X->c.width/2,X->c.y+X->c.height/2-34,X->large?64:48,UI_ICON_BOOK_OPEN,0x90);hc_center(fb,X,X->c.y+X->c.height/2+24,24,16,"Chưa đọc sách nào",0x30);hc_center(fb,X,X->c.y+X->c.height/2+54,20,14,"Chạm để mở kệ sách",0x70);return;}
    EpdRect cv,tx;const bool wide=hcb_cover_rects(X->c,&cv,&tx);
    draw_cover(fb,b,cv);
    const int px=X->large?28:22,lh=px+8;
    int y=tx.y+px/2+2;
    int lines=(tx.height-(wide?96:70))/lh;if(lines>3)lines=3;if(lines<1)lines=1;
    y+=hc_wrap(fb,X->bg,tx.x,y,tx.width,lines,px,lh,0x10,b->title,EPD_DRAW_ALIGN_LEFT)*lh;
    if(b->author[0]&&y+22<tx.y+tx.height-52){char a[128];snprintf(a,sizeof(a),"%s",b->author);fit(a,px-4,tx.width);label_on(fb,tx.x,y+2,px-4,a,EPD_DRAW_ALIGN_LEFT,0x60,X->bg);}
    unsigned pct=b->has_progress?b->progress.pct:0;if(pct>100)pct=100;
    char v[32];snprintf(v,sizeof(v),"Đã đọc %u%%",pct);
    label_on(fb,tx.x,tx.y+tx.height-30,px-2,v,EPD_DRAW_ALIGN_LEFT,0x30,X->bg);
    hc_bar(fb,tx.x,tx.y+tx.height-12,tx.width,8,(int)pct);
}
static void hcb_continue(uint8_t *fb,const hcx_t *X) {
    home_book_t *b=featured();const bool has=b->path[0]!=0;
    const int h=X->large?76:60,y=X->c.y+(X->c.height-h)/2+(has&&X->large?18:0);
    EpdRect btn={X->c.x,y,X->c.width,h};
    ui_fill_round_rect(fb,btn,h/2,0x20);
    const char *t=has?"Đọc tiếp":"Tới kệ sách";const int px=X->large?30:24;
    label(fb,btn.x+btn.width/2-(has?14:0),btn.y+h/2,fit_px(t,px,btn.width-90,16),t,EPD_DRAW_ALIGN_CENTER,0xff);
    if(has)ui_draw_icon(fb,btn.x+btn.width/2+ui_text_fixed_width_px(px,t)/2+10,btn.y+h/2,px-2,UI_ICON_CHEVRON_RIGHT,0xff);
    if(has&&X->large){char a[128];snprintf(a,sizeof(a),"%s",b->title);fit(a,22,X->c.width);label_on(fb,X->c.x+X->c.width/2,btn.y-24,22,a,EPD_DRAW_ALIGN_CENTER,0x50,X->bg);}
}
static int hc_recent_list(const home_book_t *out[7]) {
    int n=0;
    for(int i=0;i<7;++i){const home_book_t *b=book_at(i);if(!b->path[0])continue;bool dup=false;for(int k=0;k<n;++k)if(!strcmp(out[k]->path,b->path))dup=true;if(!dup)out[n++]=b;}
    return n;
}
static EpdRect hc_recent_rect(EpdRect c,bool large,int k,int n) {
    const int cnt=n<(large?5:3)?n:(large?5:3);
    const int w=(c.width-(cnt-1)*10)/(cnt?cnt:1);int h=w*140/100;if(h>c.height-28)h=c.height-28;
    return (EpdRect){c.x+k*(w+10),c.y+(c.height-28-h)/2,w,h};
}
static void hcb_recent(uint8_t *fb,const hcx_t *X) {
    const home_book_t *l[7];const int n=hc_recent_list(l);
    if(!n){hc_hint(fb,X,"Chưa có sách gần đây",NULL);return;}
    const int cnt=n<(X->large?5:3)?n:(X->large?5:3);
    for(int k=0;k<cnt;++k){
        const EpdRect r=hc_recent_rect(X->c,X->large,k,n);
        draw_cover(fb,l[k],r);
        unsigned pct=l[k]->has_progress?l[k]->progress.pct:0;if(pct>100)pct=100;
        char v[8];snprintf(v,sizeof(v),"%u%%",pct);label_on(fb,r.x+r.width/2,r.y+r.height+16,20,v,EPD_DRAW_ALIGN_CENTER,0x50,X->bg);
    }
}
static void hcb_clock(uint8_t *fb,const hcx_t *X) {
    char t[16]="--:--",d[48]="Chưa đặt giờ";
    if(s_hc.dok){hd_fmt_time(s_date.tm_hour,s_date.tm_min,t,sizeof(t));hd_fmt_date(s_date.tm_wday,s_date.tm_mday,s_date.tm_mon+1,d,sizeof(d));}
    const int cy=X->c.y+X->c.height/2;
    hc_center(fb,X,cy-(X->large?20:12),X->large?120:76,36,t,0x10);
    hc_center(fb,X,cy+(X->large?62:36),X->large?30:22,16,d,0x40);
}
static void hcb_flip(uint8_t *fb,const hcx_t *X) {
    char t[16]="----";if(s_hc.dok)snprintf(t,sizeof(t),"%02d%02d",s_date.tm_hour,s_date.tm_min);
    const int gap=8,mid=X->c.width>=330?26:18;
    int cw=(X->c.width-2*gap-mid)/4;int ch=cw*135/100;const int room=X->c.height-(X->large?44:0);if(ch>room){ch=room;}
    const int total=4*cw+2*gap+mid,x0=X->c.x+(X->c.width-total)/2,y0=X->c.y+(room-ch)/2;
    for(int i=0;i<4;++i){
        const int x=x0+i*(cw+gap)+(i>=2?mid-gap:0);
        EpdRect r={x,y0,cw,ch};ui_fill_round_rect(fb,r,10,0x28);
        char one[2]={t[i],0};
        label(fb,x+cw/2,y0+ch/2,fit_px(one,ch*62/100,cw-8,24),one,EPD_DRAW_ALIGN_CENTER,0xff);
        ui_fill_rect_fast((EpdRect){x,y0+ch/2-1,cw,2},0x98,fb);
    }
    epd_fill_circle(x0+2*cw+gap+(gap+mid)/2-gap/2-2+2,y0+ch/2-ch/6,3,0x30,fb);epd_fill_circle(x0+2*cw+gap+(gap+mid)/2-gap/2-2+2,y0+ch/2+ch/6,3,0x30,fb);
    if(X->large&&s_hc.dok){char d[48];hd_fmt_date(s_date.tm_wday,s_date.tm_mday,s_date.tm_mon+1,d,sizeof(d));hc_center(fb,X,X->c.y+X->c.height-18,24,16,d,0x50);}
}
static void hcb_date(uint8_t *fb,const hcx_t *X) {
    if(!s_hc.dok){hc_hint(fb,X,"Chưa đặt ngày giờ",NULL);return;}
    char v[64];const int cy=X->c.y+X->c.height/2;
    hc_center(fb,X,cy-(X->large?96:70),X->large?32:24,16,HC_WD[s_date.tm_wday],0x40);
    snprintf(v,sizeof(v),"%d",s_date.tm_mday);hc_center(fb,X,cy-(X->large?8:2),X->large?150:100,48,v,0x10);
    snprintf(v,sizeof(v),"Tháng %d, %d",s_date.tm_mon+1,s_date.tm_year+1900);hc_center(fb,X,cy+(X->large?82:58),X->large?26:20,14,v,0x40);
    lunar_date_t ld=lunar_vi_from_solar(s_date.tm_mday,s_date.tm_mon+1,s_date.tm_year+1900);
    char lu[40]={0};if(ld.day){lunar_vi_short(&ld,lu,sizeof(lu));hc_center(fb,X,cy+(X->large?116:86),X->large?24:18,14,lu,0x70);}
}
static void hcb_calendar(uint8_t *fb,const hcx_t *X) {
    if(!s_hc.dok){hc_hint(fb,X,"Chưa đặt ngày giờ",NULL);return;}
    const int y=s_date.tm_year+1900,m=s_date.tm_mon+1,days=hc_month_days(y,m);
    const int start=(hc_weekday(hc_days_from_civil(y,m,1))+6)%7;       /* Monday first */
    char v[40];snprintf(v,sizeof(v),"Tháng %d · %d",m,y);
    hc_center(fb,X,X->c.y+12,X->large?26:20,14,v,0x30);
    static const char *const hdr[7]={"T2","T3","T4","T5","T6","T7","CN"};
    const int colw=X->c.width/7,x0=X->c.x+(X->c.width-colw*7)/2,hy=X->c.y+(X->large?50:40);
    int rowh=(X->c.y+X->c.height-hy-16)/6;if(rowh>46)rowh=46;
    int px=rowh>=38?24:rowh>=30?20:16;
    for(int i=0;i<7;++i)label_on(fb,x0+i*colw+colw/2,hy,px-2<14?14:px-2,hdr[i],EPD_DRAW_ALIGN_CENTER,i==6?0x40:0x70,X->bg);
    const unsigned goal=app_settings_home_goal_minutes();
    for(int d=1;d<=days;++d){
        const int cell=start+d-1,cx=x0+(cell%7)*colw+colw/2,cy=hy+22+rowh/2+(cell/7)*rowh;
        const bool today=d==s_date.tm_mday;char n[4];snprintf(n,sizeof(n),"%d",d);
        if(today)epd_fill_circle(cx,cy,px/2+4,0x20,fb);
        label_on(fb,cx,cy,px,n,EPD_DRAW_ALIGN_CENTER,today?0xff:d>s_date.tm_mday?0x90:0x20,today?0x20:X->bg);
        if(goal&&s_reading_days_valid&&s_reading_days[d-1]>=goal*60)ui_fill_rect_fast((EpdRect){cx-8,cy+px/2+5,16,2},0x30,fb);
    }
}
static void hcb_today(uint8_t *fb,const hcx_t *X) {
    unsigned seconds=today_seconds();if(s_hs_today>seconds)seconds=s_hs_today;
    const unsigned goal=app_settings_home_goal_minutes();char v[48];
    const bool wide=X->c.width>=330;
    int r=wide?X->c.height/2-4:(X->c.height-52)/2-2;if(r>X->c.width/2-6)r=X->c.width/2-6;if(r>96)r=96;if(r<34)r=34;
    const int cx=wide?X->c.x+r+6:X->c.x+X->c.width/2,cy=wide?X->c.y+X->c.height/2:X->c.y+r+4;
    ring(fb,cx,cy,r,r/5+4,seconds,goal*60);
    snprintf(v,sizeof(v),"%d%%",hs_goal_pct(seconds,goal));label_on(fb,cx,cy,r>60?34:24,v,EPD_DRAW_ALIGN_CENTER,0x20,X->bg);
    snprintf(v,sizeof(v),"%u / %u phút",seconds/60,goal);
    if(wide){label_on(fb,cx+r+24,cy-20,22,"Hôm nay",EPD_DRAW_ALIGN_LEFT,0x60,X->bg);label_on(fb,cx+r+24,cy+16,fit_px(v,36,X->c.width-2*r-40,20),v,EPD_DRAW_ALIGN_LEFT,0x20,X->bg);}
    else hc_center(fb,X,cy+r+28,24,16,v,0x20);
}
static void hcb_streak(uint8_t *fb,const hcx_t *X) {
    char v[32];const int cy=X->c.y+X->c.height/2;
    snprintf(v,sizeof(v),"%d",s_hs_streak);
    hc_center(fb,X,cy-(X->large?12:6),X->large?130:90,40,v,0x10);
    hc_center(fb,X,cy+(X->large?66:44),X->large?28:22,14,"ngày liên tiếp",0x50);
    if(X->large){snprintf(v,sizeof(v),"Kỷ lục: %d ngày",s_hc.record);hc_center(fb,X,cy+104,22,14,v,0x70);}
}
static void hcb_week(uint8_t *fb,const hcx_t *X) {
    static const char *const wd[7]={"CN","T2","T3","T4","T5","T6","T7"};
    unsigned goal=app_settings_home_goal_minutes(),mx=goal?goal:1,total=0;
    for(int i=0;i<7;++i){if(s_hc.week[i]>mx)mx=s_hc.week[i];total+=s_hc.week[i];}
    int top=X->c.y;if(X->large){char v[40];snprintf(v,sizeof(v),"Tổng tuần: %u phút",total);label_on(fb,X->c.x,X->c.y+12,22,v,EPD_DRAW_ALIGN_LEFT,0x40,X->bg);top+=30;}
    const int base=X->c.y+X->c.height-30,room=base-top-6,slot=X->c.width/7,bw=slot*60/100;
    const int gy=base-(int)(goal*(unsigned)room/mx);
    for(int x=X->c.x;x<X->c.x+X->c.width;x+=12)ui_fill_rect_fast((EpdRect){x,gy,6,1},0x90,fb);
    const int today_wd=s_hc.today?hc_weekday(s_hc.today):-1;
    for(int i=0;i<7;++i){
        const int bx=X->c.x+i*slot+(slot-bw)/2;int h=(int)(s_hc.week[i]*(unsigned)room/mx);if(s_hc.week[i]&&h<4)h=4;
        if(h)ui_fill_round_rect(fb,(EpdRect){bx,base-h,bw,h},4,s_hc.future[i]?0xc0:i==today_wd?0x20:0x58);
        else ui_fill_rect_fast((EpdRect){bx,base-2,bw,2},0xb0,fb);
        label_on(fb,bx+bw/2,base+16,X->large?20:18,wd[i],EPD_DRAW_ALIGN_CENTER,i==today_wd?0x10:0x70,X->bg);
    }
}
static void hc_text_block(uint8_t *fb,const hcx_t *X,const char *text,const char *meta,uint8_t gray) {
    const int px=X->large?28:22,lh=px+8,meta_h=meta[0]?28:0;
    int lines=(X->c.height-meta_h)/lh;if(lines>6)lines=6;
    hc_wrap(fb,X->bg,X->c.x,X->c.y+px/2+2,X->c.width,lines,px,lh,gray,text,EPD_DRAW_ALIGN_LEFT);
    if(meta[0]){char m[100];snprintf(m,sizeof(m),"%s",meta);fit(m,20,X->c.width);label_on(fb,X->c.x+X->c.width,X->c.y+X->c.height-12,20,m,EPD_DRAW_ALIGN_RIGHT,0x70,X->bg);}
}
static void hcb_pinned(uint8_t *fb,const hcx_t *X) {
    if(!s_hs_quote_valid){hc_hint(fb,X,"Chưa ghim ghi chú","Chạm để mở Ghi chú");return;}
    hc_text_block(fb,X,s_hs_quote,s_hs_meta,0x20);
}
static void hcb_quote(uint8_t *fb,const hcx_t *X) {
    if(!s_hc.has_quote){hc_hint(fb,X,"Chưa lưu trích dẫn","Dùng \"Trích\" khi đọc sách");return;}
    hc_text_block(fb,X,s_hc.quote,s_hc.qmeta,0x20);
}
static void hcb_pomo(uint8_t *fb,const hcx_t *X) {
    const int64_t now=fun_now();const pomo_t *p=&g_fun_pomo;char v[48];
    const int cy=X->c.y+X->c.height/2;
    const bool run=p->phase!=POMO_IDLE;
    ui_draw_icon(fb,X->c.x+X->c.width/2,cy-(X->large?60:46),X->large?48:36,UI_ICON_CLOCK,run?0x20:0x90);
    if(run){snprintf(v,sizeof(v),"%d",pomo_display_minutes(p,now));hc_center(fb,X,cy+(X->large?10:4),X->large?96:64,32,v,0x10);
        snprintf(v,sizeof(v),"phút · %s%s",p->phase==POMO_WORK?"làm việc":"nghỉ",p->paused?" (dừng)":"");hc_center(fb,X,cy+(X->large?66:42),X->large?24:18,12,v,0x50);}
    else {hc_center(fb,X,cy+(X->large?8:2),X->large?36:26,16,"Sẵn sàng",0x30);hc_center(fb,X,cy+(X->large?50:30),X->large?22:18,12,"Chạm để mở Tiện ích",0x70);}
    if(X->large){snprintf(v,sizeof(v),"Hôm nay: %d phiên",pomo_today(p,now));hc_center(fb,X,cy+100,22,14,v,0x50);}
}
static void hc_row_box(uint8_t *fb,int x,int y,bool done,uint8_t bg) {
    (void)bg;EpdRect b={x,y-11,22,22};ui_draw_round_rect(fb,b,5,0x40);
    if(done)ui_fill_round_rect(fb,(EpdRect){x+5,y-6,12,12},3,0x20);
}
static void hcb_habits(uint8_t *fb,const hcx_t *X) {
    if(!s_hc.has_habits||!s_hc.habits.count){hc_hint(fb,X,"Chưa có thói quen","Thêm ở Tiện ích › Thói quen");return;}
    char v[48];snprintf(v,sizeof(v),"%d / %d xong hôm nay",s_hc.habits_done,s_hc.habits.count);
    label_on(fb,X->c.x,X->c.y+12,X->large?24:20,v,EPD_DRAW_ALIGN_LEFT,0x30,X->bg);
    const int rows=(X->c.height-34)/38,max=X->large?5:3;
    for(int i=0;i<s_hc.habits.count&&i<max&&i<rows;++i){
        const int y=X->c.y+52+i*38;
        hc_row_box(fb,X->c.x,y,s_hc.dok&&habit_done(&s_hc.habits,i,s_hc.today,s_hc.today),X->bg);
        char n[HABIT_NAME];snprintf(n,sizeof(n),"%s",s_hc.habits.items[i].name);fit(n,22,X->c.width-34);
        label_on(fb,X->c.x+32,y,22,n,EPD_DRAW_ALIGN_LEFT,0x20,X->bg);
    }
}
static void hcb_todo(uint8_t *fb,const hcx_t *X) {
    if(!s_hc.todo_n){hc_hint(fb,X,s_hc.todo_open?"Không đọc được danh sách":"Không còn việc nào","Thêm ở Tiện ích › Việc cần làm");return;}
    char v[48];snprintf(v,sizeof(v),"%d việc chưa xong",s_hc.todo_open);
    label_on(fb,X->c.x,X->c.y+12,X->large?24:20,v,EPD_DRAW_ALIGN_LEFT,0x30,X->bg);
    const int rows=(X->c.height-34)/38,max=X->large?5:3;
    for(int i=0;i<s_hc.todo_n&&i<max&&i<rows;++i){
        const int y=X->c.y+52+i*38;
        hc_row_box(fb,X->c.x,y,false,X->bg);
        char n[48];snprintf(n,sizeof(n),"%s",s_hc.todo[i]);fit(n,22,X->c.width-34);
        label_on(fb,X->c.x+32,y,22,n,EPD_DRAW_ALIGN_LEFT,0x20,X->bg);
    }
}
static const wx_data_t *hc_weather(void) {
    const wx_loc_t *loc=weather_loc();const wx_data_t *d=weather_cache();
    return d&&wx_data_matches(d,loc->lat_e4,loc->lon_e4)&&wx_fresh(d,fun_now(),24*3600)?d:NULL;   /* cache only, never the network */
}
static void hcb_weather(uint8_t *fb,const hcx_t *X) {
    const wx_data_t *d=hc_weather();
    if(!d){hc_hint(fb,X,"Chưa có thời tiết","Mở Tiện ích › Thời tiết để tải");return;}
    char v[64];const int cx=X->c.x+X->c.width/2,cy=X->c.y+X->c.height/2;
    weather_icon_draw(fb,cx,cy-(X->large?56:40),X->large?88:64,wx_code_icon(d->cur_code),0x30);
    snprintf(v,sizeof(v),"%d°C",wx_round(d->cur_temp_x10));hc_center(fb,X,cy+(X->large?36:30),X->large?64:44,24,v,0x10);
    hc_center(fb,X,cy+(X->large?80:62),X->large?26:20,14,wx_code_text(d->cur_code),0x40);
    if(X->large){snprintf(v,sizeof(v),"%s · ẩm %d%%",d->name,d->cur_hum);hc_center(fb,X,cy+112,22,14,v,0x70);}
}
static void hcb_forecast(uint8_t *fb,const hcx_t *X) {
    const wx_data_t *d=hc_weather();
    if(!d||d->d_n<3){hc_hint(fb,X,"Chưa có dự báo","Mở Tiện ích › Thời tiết để tải");return;}
    const int n=3,w=X->c.width/n;
    for(int i=0;i<n;++i){
        const int cx=X->c.x+i*w+w/2;char v[32];
        const int wd=hc_weekday(d->day0+i);
        if(i==0)snprintf(v,sizeof(v),"Nay");else if(wd==0)snprintf(v,sizeof(v),"CN");else snprintf(v,sizeof(v),"T%d",wd+1);
        label_on(fb,cx,X->c.y+16,X->large?24:20,v,EPD_DRAW_ALIGN_CENTER,0x50,X->bg);
        weather_icon_draw(fb,cx,X->c.y+X->c.height/2-4,X->large?64:46,wx_code_icon(d->d_code[i]),0x30);
        snprintf(v,sizeof(v),"%d°",wx_round(d->d_max_x10[i]));label_on(fb,cx,X->c.y+X->c.height-52,X->large?30:24,v,EPD_DRAW_ALIGN_CENTER,0x10,X->bg);
        snprintf(v,sizeof(v),"%d°",wx_round(d->d_min_x10[i]));label_on(fb,cx,X->c.y+X->c.height-18,X->large?24:20,v,EPD_DRAW_ALIGN_CENTER,0x70,X->bg);
    }
}
static void hcb_battery(uint8_t *fb,const hcx_t *X) {
    const pmu_snapshot_t *p=read_pico_pmu_get();const int pct=pmu_battery_percent(p);char v[32];
    const int cy=X->c.y+X->c.height/2;
    if(pct<0)snprintf(v,sizeof(v),"--%%");else snprintf(v,sizeof(v),"%d%%",pct);
    hc_center(fb,X,cy-(X->large?28:20),X->large?110:70,32,v,0x10);
    const int bw=X->c.width*70/100;if(pct>=0)hc_bar(fb,X->c.x+(X->c.width-bw)/2,cy+(X->large?40:24),bw,X->large?20:14,pct);
    hc_center(fb,X,cy+(X->large?88:56),X->large?24:18,12,pmu_battery_charging(p)?"Đang sạc":pct>=0&&pct<=15?"Pin yếu":"Pin",0x50);
}
static void hcb_wifi(uint8_t *fb,const hcx_t *X) {
    read_pico_transfer_status_t s;read_pico_transfer_get_status(&s);
    const int cx=X->c.x+X->c.width/2,cy=X->c.y+X->c.height/2;
    ui_draw_icon(fb,cx,cy-(X->large?52:38),X->large?64:48,UI_ICON_WIFI,s.network_ready?0x20:0xa0);
    hc_center(fb,X,cy+(X->large?10:12),X->large?32:24,16,s.network_ready?"Đã kết nối":s.wifi_enabled?"Đang kết nối":"Wi-Fi tắt",0x20);
    if(s.wifi_ssid[0]&&s.wifi_enabled)hc_center(fb,X,cy+(X->large?50:44),X->large?24:18,12,s.wifi_ssid,0x50);
    if(s.network_ready&&s.url[0]&&X->large)hc_center(fb,X,cy+82,22,12,s.url,0x70);
}
static void hcb_shortcut(uint8_t *fb,const hcx_t *X,int block) {
    static const char *const name[4]={"Kệ sách","Ghi chú","Tiện ích","Cài đặt"};
    static const ui_icon_t ic[4]={UI_ICON_LIBRARY_BIG,UI_ICON_FILE,UI_ICON_LAYOUT_GRID,UI_ICON_SLIDERS_HORIZONTAL};
    const int k=block-HCB_SC_SHELF,cx=X->c.x+X->c.width/2,cy=X->c.y+X->c.height/2;
    ui_draw_icon(fb,cx,cy-(X->large?18:14),X->large?84:60,ic[k],0x20);
    hc_center(fb,X,cy+(X->large?56:42),X->large?30:24,16,name[k],0x20);
}
static void hcb_message(uint8_t *fb,const hcx_t *X) {
    const hc_state_t *st=home_custom_get();
    if(!st->msg[0]){hc_hint(fb,X,"Chạm để gõ lời nhắn","bằng bàn phím Telex");return;}
    const int px=X->large?38:26,lh=px+10;int lines=X->c.height/lh;if(lines>6)lines=6;
    text_span_t sp[6];bool cut=false;int p=px;
    const int n=hs_fit_lines(st->msg,X->c.width,lines,span_width,&p,sp,&cut);
    const int y0=X->c.y+(X->c.height-n*lh)/2+lh/2;
    for(int i=0;i<n;++i){char line[200];span_line(line,sizeof(line),st->msg,sp[i],cut&&i==n-1,px,X->c.width);label_on(fb,X->c.x+X->c.width/2,y0+i*lh,px,line,EPD_DRAW_ALIGN_CENTER,0x20,X->bg);}
}
static void hc_moon_draw(uint8_t *fb,int cx,int cy,int r,int age_x10) {
    const float ph=(float)age_x10/295.30588f*6.2831853f,k=cosf(ph);const bool waxing=age_x10<148;
    epd_fill_circle(cx,cy,r,0x58,fb);
    for(int y=-r;y<=r;++y){
        const int hw=(int)sqrtf((float)(r*r-y*y));int a,b;
        if(waxing){a=(int)(k*hw);b=hw;}else{a=-hw;b=-(int)(k*hw);}
        if(b>a)ui_fill_rect_fast((EpdRect){cx+a,cy+y,b-a+1,1},0xf4,fb);
    }
    ui_draw_round_rect(fb,(EpdRect){cx-r,cy-r,2*r,2*r},r,0x20);
}
static void hcb_night(uint8_t *fb,const hcx_t *X) {
    if(!s_hc.dok){hc_hint(fb,X,"Chưa đặt ngày giờ",NULL);return;}
    const int age=hc_moon_age_x10(s_hc.today),cx=X->c.x+X->c.width/2;
    int r=(X->c.height-60)/2;if(r>X->c.width/2-12)r=X->c.width/2-12;{const int rmax=X->large?90:64;if(r>rmax)r=rmax;}if(r<24)r=24;
    const int cy=X->c.y+r+8;char v[48];
    if(X->large)for(int i=0;i<9;++i){const int sx=X->c.x+((i*97+31)%X->c.width),sy=X->c.y+((i*61+17)%(X->c.height-40));if(abs(sx-cx)>r+8||abs(sy-cy)>r+8)epd_fill_circle(sx,sy,i%3?1:2,0x70,fb);}
    hc_moon_draw(fb,cx,cy,r,age);
    hc_center(fb,X,cy+r+20,X->large?26:20,14,hc_moon_name(age),0x20);
    snprintf(v,sizeof(v),"sáng %d%% · %d,%d ngày tuổi",hc_moon_lit_pct(age),age/10,age%10);
    if(X->large)hc_center(fb,X,cy+r+48,20,12,v,0x70);
}
static void hcb_countdown(uint8_t *fb,const hcx_t *X) {
    if(!s_hc.cd_ok){hc_hint(fb,X,"Chạm để đặt ngày","Gõ: 31/12/2027 Giao thừa");return;}
    const int left=(int)(s_hc.cd_day-s_hc.today),cy=X->c.y+X->c.height/2;char v[48];
    snprintf(v,sizeof(v),"%d",left<0?-left:left);
    if(left==0)hc_center(fb,X,cy-4,X->large?64:44,24,"Hôm nay!",0x10);
    else {hc_center(fb,X,cy-(X->large?12:8),X->large?130:90,40,v,0x10);hc_center(fb,X,cy+(X->large?66:44),X->large?26:20,14,left<0?"ngày đã qua":"ngày nữa",0x50);}
    if(s_hc.cd_label[0])hc_center(fb,X,X->c.y+X->c.height-14,X->large?26:20,12,s_hc.cd_label,0x30);
}
static void hcb_bookstats(uint8_t *fb,const hcx_t *X) {
    const int cy=X->c.y+X->c.height/2;char v[32];
    const int w=X->c.width/2;
    for(int i=0;i<2;++i){
        const int cx=X->c.x+i*w+w/2;
        snprintf(v,sizeof(v),"%d",i?s_hc.books_done:s_hc.books_recent);
        label_on(fb,cx,cy-8,fit_px(v,X->large?96:64,w-8,28),v,EPD_DRAW_ALIGN_CENTER,0x10,X->bg);
        label_on(fb,cx,cy+(X->large?50:36),X->large?22:18,i?"đã xong":"gần đây",EPD_DRAW_ALIGN_CENTER,0x50,X->bg);
    }
    ui_fill_rect_fast((EpdRect){X->c.x+w-1,cy-40,2,80},0xc0,fb);
}
static void hc_block_draw(uint8_t *fb,const hcx_t *X,int block) {
    switch(block){
    case HCB_BOOK:hcb_book(fb,X);break;case HCB_CONTINUE:hcb_continue(fb,X);break;case HCB_RECENT:hcb_recent(fb,X);break;
    case HCB_CLOCK:hcb_clock(fb,X);break;case HCB_FLIP:hcb_flip(fb,X);break;case HCB_DATE:hcb_date(fb,X);break;
    case HCB_CALENDAR:hcb_calendar(fb,X);break;case HCB_TODAY:hcb_today(fb,X);break;case HCB_STREAK:hcb_streak(fb,X);break;
    case HCB_WEEK:hcb_week(fb,X);break;case HCB_PINNED:hcb_pinned(fb,X);break;case HCB_QUOTE:hcb_quote(fb,X);break;
    case HCB_POMO:hcb_pomo(fb,X);break;case HCB_HABITS:hcb_habits(fb,X);break;case HCB_TODO:hcb_todo(fb,X);break;
    case HCB_WEATHER:hcb_weather(fb,X);break;case HCB_FORECAST:hcb_forecast(fb,X);break;case HCB_BATTERY:hcb_battery(fb,X);break;
    case HCB_WIFI:hcb_wifi(fb,X);break;case HCB_MESSAGE:hcb_message(fb,X);break;case HCB_NIGHT:hcb_night(fb,X);break;
    case HCB_COUNTDOWN:hcb_countdown(fb,X);break;case HCB_BOOKSTATS:hcb_bookstats(fb,X);break;
    case HCB_SC_SHELF:case HCB_SC_NOTES:case HCB_SC_TOOLS:case HCB_SC_SETTINGS:hcb_shortcut(fb,X,block);break;
    default:{hc_hint(fb,X,"Ô trống","Giữ ô để chọn khối");}
    }
}
static void custom_cell_draw(uint8_t *fb,int cell) {
    const hc_state_t *st=home_custom_get();hs_rect_t r;
    if(!hc_cell_rect(st->layout,cell,&r))return;
    const hcx_t X=hc_open(fb,r,st->frame,st->block[cell]);
    hc_block_draw(fb,&X,st->block[cell]);
}
static void render_root_custom(uint8_t *fb) {
    const hc_state_t *st=home_custom_get();
    s_hc.dok=date_now(&s_date);
    if(s_hc.dok)s_hc.today=hc_days_from_civil(s_date.tm_year+1900,s_date.tm_mon+1,s_date.tm_mday);
    ui_nav_status(fb);ui_text(fb,36,91,52,"Trang chủ",EPD_DRAW_ALIGN_LEFT,false);
    for(int i=0;i<hc_layout_cells(st->layout);++i)custom_cell_draw(fb,i);
    const EpdRect pill={196,1032,292,42};
    ui_fill_round_rect(fb,pill,21,0xe4);ui_draw_control_frame(fb,pill,21,0x90);
    label(fb,pill.x+pill.width/2,pill.y+pill.height/2,22,"Bố cục & khung",EPD_DRAW_ALIGN_CENTER,0x30);
    ui_nav_draw(fb,0);
}
/// Redraws the cells whose block shows the time, called once a minute; returns the union of their rectangles (0 width = none).
static EpdRect custom_minute_redraw(uint8_t *fb) {
    const hc_state_t *st=home_custom_get();EpdRect u={0};
    s_hc.dok=date_now(&s_date);
    if(s_hc.dok)s_hc.today=hc_days_from_civil(s_date.tm_year+1900,s_date.tm_mon+1,s_date.tm_mday);
    for(int i=0;i<hc_layout_cells(st->layout);++i){
        if(!hc_block_is_minute(st->block[i]))continue;
        hs_rect_t r;hc_cell_rect(st->layout,i,&r);
        custom_cell_draw(fb,i);
        u=ui_rect_union(u,hs_to_rect(r.x,r.y,r.w,r.h));
    }
    return u;
}

/* ---- mini previews + pickers ---- */
static void hc_mini(uint8_t *fb,EpdRect r,int block) {
    const int x=r.x,y=r.y,w=r.width,h=r.height,cx=x+w/2,cy=y+h/2;
    ui_fill_round_rect(fb,r,8,0xff);ui_draw_control_frame(fb,r,8,0x90);
    switch(block){
    case HCB_BOOK:ui_fill_round_rect(fb,(EpdRect){x+8,y+8,h*50/100,h-16},3,0xb0);ui_fill_round_rect(fb,(EpdRect){x+h/2+20,y+12,w-h/2-30,7},3,0x40);ui_fill_round_rect(fb,(EpdRect){x+h/2+20,y+26,w-h/2-50,7},3,0x80);hc_bar(fb,x+h/2+20,y+h-18,w-h/2-30,6,60);break;
    case HCB_CONTINUE:ui_fill_round_rect(fb,(EpdRect){x+10,cy-12,w-20,24},12,0x20);break;
    case HCB_RECENT:for(int i=0;i<3;++i)ui_fill_round_rect(fb,(EpdRect){x+10+i*(w-20)/3,y+8,(w-20)/3-6,h-16},3,(uint8_t)(0x70+i*0x20));break;
    case HCB_CLOCK:ui_fill_round_rect(fb,(EpdRect){x+14,cy-10,w-28,20},4,0x30);break;
    case HCB_FLIP:for(int i=0;i<4;++i)ui_fill_round_rect(fb,(EpdRect){x+8+i*(w-16)/4,y+10,(w-16)/4-4,h-20},4,0x30);break;
    case HCB_CALENDAR:for(int i=0;i<21;++i)ui_fill_rect_fast((EpdRect){x+10+(i%7)*(w-20)/7,y+10+(i/7)*(h-16)/3,(w-20)/7-4,6},i==9?0x20:0xa0,fb);break;
    case HCB_TODAY:epd_fill_circle(cx,cy,h/2-8,0x30,fb);epd_fill_circle(cx,cy,h/2-15,0xff,fb);break;
    case HCB_WEEK:for(int i=0;i<7;++i){const int bh=8+(i*5)%18;ui_fill_rect_fast((EpdRect){x+10+i*(w-20)/7,y+h-8-bh,(w-20)/7-4,bh},0x50,fb);}break;
    case HCB_NIGHT:epd_fill_circle(cx,cy,h/2-8,0x58,fb);epd_fill_circle(cx+8,cy,h/2-10,0xff,fb);break;
    case HCB_WEATHER:case HCB_FORECAST:epd_fill_circle(cx-8,cy,12,0x50,fb);ui_fill_round_rect(fb,(EpdRect){cx-6,cy+2,28,14},7,0x90);break;
    case HCB_STREAK:case HCB_BOOKSTATS:case HCB_COUNTDOWN:case HCB_DATE:case HCB_BATTERY:ui_fill_round_rect(fb,(EpdRect){cx-18,y+8,36,h-24},4,0x40);ui_fill_round_rect(fb,(EpdRect){cx-22,y+h-14,44,5},2,0xa0);break;
    case HCB_SC_SHELF:case HCB_SC_NOTES:case HCB_SC_TOOLS:case HCB_SC_SETTINGS:ui_fill_round_rect(fb,(EpdRect){cx-14,cy-14,28,28},6,0x50);break;
    case HCB_WIFI:ui_draw_icon(fb,cx,cy,28,UI_ICON_WIFI,0x40);break;
    case HCB_EMPTY:break;
    default:for(int i=0;i<3;++i)ui_fill_round_rect(fb,(EpdRect){x+10,y+10+i*((h-20)/3),w-20-(i==2?30:0),7},3,i?0x80:0x40);
    }
}
#define HC_PICK_ROWS 7
#define HC_PICK_Y0 190
#define HC_PICK_H 118
static int hc_pick_pages(void){return (HCB_COUNT+HC_PICK_ROWS-1)/HC_PICK_ROWS;}
static EpdRect hc_pick_row(int i){return (EpdRect){36,HC_PICK_Y0+i*HC_PICK_H,612,HC_PICK_H-10};}
static EpdRect hc_pick_prev(void){return (EpdRect){36,1020,170,56};}
static EpdRect hc_pick_next(void){return (EpdRect){478,1020,170,56};}
static void render_pick_block(uint8_t *fb) {
    header(fb,"Chọn khối");
    char v[64];snprintf(v,sizeof(v),"Ô %d · %s",s_hc_cell+1,hc_layout_name(s_hc_edit.layout));
    label(fb,36,160,22,v,EPD_DRAW_ALIGN_LEFT,0x60);
    for(int i=0;i<HC_PICK_ROWS;++i){
        const int b=s_hc_page*HC_PICK_ROWS+i;if(b>=HCB_COUNT)break;
        const EpdRect r=hc_pick_row(i);const bool cur=b==s_hc_edit.block[s_hc_cell],ok=hc_block_allowed(&s_hc_edit,s_hc_cell,b);
        ui_fill_round_rect(fb,r,14,cur?0xe0:0xf8);ui_draw_control_frame(fb,r,14,cur?0x30:0xa0);
        hc_mini(fb,(EpdRect){r.x+12,r.y+10,128,r.height-20},b);
        label_on(fb,r.x+160,r.y+r.height/2-(ok?0:12),28,hc_block_name(b),EPD_DRAW_ALIGN_LEFT,ok?0x20:0xa0,cur?0xe0:0xf8);
        if(!ok)label_on(fb,r.x+160,r.y+r.height/2+20,20,"đã dùng ở ô khác",EPD_DRAW_ALIGN_LEFT,0xa0,0xf8);
        if(cur)ui_draw_icon(fb,r.x+r.width-36,r.y+r.height/2,30,UI_ICON_BOOKMARK_CHECK,0x20);
    }
    snprintf(v,sizeof(v),"%d / %d",s_hc_page+1,hc_pick_pages());label(fb,342,1048,24,v,EPD_DRAW_ALIGN_CENTER,0x50);
    for(int k=0;k<2;++k){const EpdRect b=k?hc_pick_next():hc_pick_prev();const bool on=k?s_hc_page<hc_pick_pages()-1:s_hc_page>0;
        ui_fill_round_rect(fb,b,28,on?0x30:0xe0);label(fb,b.x+b.width/2,b.y+b.height/2,24,k?"Sau ›":"‹ Trước",EPD_DRAW_ALIGN_CENTER,on?0xff:0xa0);}
}
#define HC_LAY_Y0 186
static EpdRect hc_lay_rect(int i){return (EpdRect){36+(i%2)*312,HC_LAY_Y0+(i/2)*172,300,160};}
static EpdRect hc_frame_rect(int i){return (EpdRect){36+i*208,892,196,96};}
static EpdRect hc_style_btn(void){return (EpdRect){36,1004,612,60};}
static void hc_lay_thumb(uint8_t *fb,EpdRect r,int layout) {
    const int pad=8,tw=r.width-2*pad,th=r.height-34-pad;
    hs_rect_t c;
    for(int i=0;hc_cell_rect(layout,i,&c);++i){
        const int x=r.x+pad+(c.x-30)*tw/624,y=r.y+pad+(c.y-162)*th/864,w=c.w*tw/624,h=c.h*th/864;
        ui_fill_round_rect(fb,(EpdRect){x,y,w,h},3,(uint8_t)(0x90+(i%3)*0x18));
    }
}
static void render_pick_layout(uint8_t *fb) {
    header(fb,"Bố cục & khung");
    for(int i=0;i<HC_LAYOUTS;++i){
        const EpdRect r=hc_lay_rect(i);const bool cur=i==s_hc_edit.layout;
        ui_fill_round_rect(fb,r,14,cur?0xe0:0xf8);ui_draw_control_frame(fb,r,14,cur?0x30:0xa0);
        hc_lay_thumb(fb,r,i);
        label_on(fb,r.x+r.width/2,r.y+r.height-18,20,hc_layout_name(i),EPD_DRAW_ALIGN_CENTER,0x30,cur?0xe0:0xf8);
    }
    label(fb,36,877,22,"Kiểu khung",EPD_DRAW_ALIGN_LEFT,0x50);
    static const char *const fn[HC_FRAMES]={"Tiêu đề kẻ","Thẻ nền","Viền mảnh"};
    for(int i=0;i<HC_FRAMES;++i){
        const EpdRect r=hc_frame_rect(i);const bool cur=i==s_hc_edit.frame;
        ui_fill_round_rect(fb,r,12,cur?0xe0:0xf8);ui_draw_control_frame(fb,r,12,cur?0x30:0xa0);
        const EpdRect m={r.x+14,r.y+10,r.width-28,48};
        if(i==0){ui_fill_rect_fast((EpdRect){m.x,m.y+16,m.width,2},0x70,fb);ui_fill_round_rect(fb,(EpdRect){m.x,m.y+4,60,8},3,0x60);}
        else if(i==1){ui_fill_round_rect(fb,m,10,0xff);ui_draw_round_rect(fb,m,10,0xc8);ui_fill_round_rect(fb,(EpdRect){m.x+8,m.y+8,50,8},3,0x60);}
        else {ui_draw_round_rect(fb,m,10,0x58);ui_fill_round_rect(fb,(EpdRect){m.x+8,m.y+8,50,8},3,0x60);}
        label_on(fb,r.x+r.width/2,r.y+r.height-14,20,fn[i],EPD_DRAW_ALIGN_CENTER,0x30,cur?0xe0:0xf8);
    }
    const EpdRect b=hc_style_btn();ui_fill_round_rect(fb,b,28,0x30);label(fb,b.x+b.width/2,b.y+b.height/2,24,"Đổi kiểu trang chủ",EPD_DRAW_ALIGN_CENTER,0xff);
}

/* ---- touch ---- */
static EpdRect custom_control(int x,int y) {
    const hc_state_t *st=home_custom_get();
    const EpdRect pill={196,1032,292,42};
    if(hc_hit(pill,x,y))return pill;
    const int c=hc_cell_at(st->layout,x,y);hs_rect_t r;
    if(c>=0&&hc_cell_rect(st->layout,c,&r)&&st->block[c]!=HCB_EMPTY&&st->block[c]!=HCB_CLOCK&&st->block[c]!=HCB_FLIP&&st->block[c]!=HCB_DATE&&st->block[c]!=HCB_CALENDAR&&st->block[c]!=HCB_NIGHT)return hs_to_rect(r.x,r.y,r.w,r.h);
    return (EpdRect){0};
}
static void custom_commit_msg(const char *t){hc_state_t s=*home_custom_get();snprintf(s.msg,sizeof(s.msg),"%s",t);home_custom_set(&s);}
static void custom_commit_cd(const char *t){hc_state_t s=*home_custom_get();snprintf(s.cd,sizeof(s.cd),"%s",t);home_custom_set(&s);}
extern void app_fun_open_edit(const char *title,const char *hint,size_t cap,const char *initial,void (*commit)(const char *));
static void custom_open_editor(app_ctx_t *ctx,int block) {
    extern const app_desc_t app_fun;const hc_state_t *st=home_custom_get();
    if(block==HCB_MESSAGE)app_fun_open_edit("Lời nhắn","Hiện trong ô trên trang chủ",HC_MSG_MAX+1,st->msg,custom_commit_msg);
    else app_fun_open_edit("Đếm ngược","Gõ ngày rồi tên: 31/12/2027 Giao thừa (hoặc 8/3 Quốc tế Phụ nữ)",HC_CD_MAX+1,st->cd,custom_commit_cd);
    ctx->request_app=&app_fun;
}
static app_redraw_t custom_tap(app_ctx_t *ctx,int x,int y,bool restore) {
    extern const app_desc_t app_fun;
    int tab=ui_nav_hit(x,y);if(tab>=0){ui_nav_request(ctx,tab);return APP_REDRAW_NONE;}
    const hc_state_t *st=home_custom_get();
    if(hc_hit((EpdRect){196,1032,292,42},x,y)){s_hc_edit=*st;s_view=HOME_PICK_LAYOUT;return APP_REDRAW_PAGE;}
    const int c=hc_cell_at(st->layout,x,y);
    if(c>=0) {
        const int b=st->block[c];home_book_t *bk=featured();
        switch(b){
        case HCB_BOOK:case HCB_CONTINUE:
            if(bk->path[0]&&app_book_request_open_from_home(bk->path)){
#if KIIKO_BOARD_METALIO47
                (void)metalio_haptic_click();
#endif
                ui_nav_request(ctx,1);return APP_REDRAW_NONE;}
            ui_nav_request(ctx,1);return APP_REDRAW_NONE;
        case HCB_RECENT:{
            const home_book_t *l[7];const int n=hc_recent_list(l);hs_rect_t r;hc_cell_rect(st->layout,c,&r);
            const hcx_t X={.c={r.x+(st->frame==1?14:st->frame==2?12:4),r.y+44,r.w-30,r.h-60},.large=hc_size_class(r.w,r.h)==HC_LARGE};
            const int cnt=n<(X.large?5:3)?n:(X.large?5:3);
            for(int k=0;k<cnt;++k)if(hc_hit(hc_recent_rect(X.c,X.large,k,n),x,y)&&app_book_request_open_from_home(l[k]->path)){ui_nav_request(ctx,1);return APP_REDRAW_NONE;}
            ui_nav_request(ctx,1);return APP_REDRAW_NONE;}
        case HCB_BOOKSTATS:case HCB_SC_SHELF:ui_nav_request(ctx,1);return APP_REDRAW_NONE;
        case HCB_SC_SETTINGS:ui_nav_request(ctx,3);return APP_REDRAW_NONE;
        case HCB_TODAY:refresh_days();s_goal_draft=app_settings_home_goal_minutes();s_view=HOME_GOAL;s_save_error=false;return APP_REDRAW_PAGE;
        case HCB_STREAK:case HCB_WEEK:{extern void app_fun_open_streak(int tab);app_fun_open_streak(0);ctx->request_app=&app_fun;return APP_REDRAW_NONE;}
        case HCB_PINNED:case HCB_QUOTE:case HCB_SC_NOTES:{extern void app_fun_open_notes(void);app_fun_open_notes();ctx->request_app=&app_fun;return APP_REDRAW_NONE;}
        case HCB_POMO:case HCB_HABITS:case HCB_TODO:case HCB_WEATHER:case HCB_FORECAST:case HCB_SC_TOOLS:ctx->request_app=&app_fun;return APP_REDRAW_NONE;
        case HCB_MESSAGE:case HCB_COUNTDOWN:custom_open_editor(ctx,b);return APP_REDRAW_NONE;
        default:break;
        }
    }
    if(restore){s_area=control_feedback_area(s_pressed);return APP_REDRAW_AREA;}
    return APP_REDRAW_NONE;
}
/// Long press on the root page of the style: a cell opens the block picker, anywhere else the layout picker. Always handled.
static app_redraw_t custom_long_press(int x,int y) {
    const hc_state_t *st=home_custom_get();
    s_hc_edit=*st;
    const int c=hc_cell_at(st->layout,x,y);
    if(c>=0){s_hc_cell=c;s_hc_page=st->block[c]/HC_PICK_ROWS;s_view=HOME_PICK_BLOCK;}
    else s_view=HOME_PICK_LAYOUT;
    return APP_REDRAW_PAGE;
}
static app_redraw_t custom_pick_tap(app_ctx_t *ctx,int x,int y) {
    if(s_view==HOME_PICK_BLOCK) {
        if(hc_hit(hc_pick_prev(),x,y)&&s_hc_page>0){--s_hc_page;return APP_REDRAW_PAGE;}
        if(hc_hit(hc_pick_next(),x,y)&&s_hc_page<hc_pick_pages()-1){++s_hc_page;return APP_REDRAW_PAGE;}
        for(int i=0;i<HC_PICK_ROWS;++i){
            const int b=s_hc_page*HC_PICK_ROWS+i;if(b>=HCB_COUNT||!hc_hit(hc_pick_row(i),x,y))continue;
            if(!hc_block_allowed(&s_hc_edit,s_hc_cell,b))return APP_REDRAW_NONE;
            s_hc_edit.block[s_hc_cell]=(uint8_t)b;s_save_error=!home_custom_set(&s_hc_edit);
            s_view=HOME_ROOT;custom_refresh_cache();
            if(!s_save_error&&((b==HCB_MESSAGE&&!s_hc_edit.msg[0])||(b==HCB_COUNTDOWN&&!s_hc_edit.cd[0])))custom_open_editor(ctx,b);
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }
    for(int i=0;i<HC_LAYOUTS;++i)if(hc_hit(hc_lay_rect(i),x,y)){if(i!=s_hc_edit.layout)hc_set_layout(&s_hc_edit,i);s_save_error=!home_custom_set(&s_hc_edit);custom_refresh_cache();return APP_REDRAW_PAGE;}
    for(int i=0;i<HC_FRAMES;++i)if(hc_hit(hc_frame_rect(i),x,y)){s_hc_edit.frame=(uint8_t)i;s_save_error=!home_custom_set(&s_hc_edit);return APP_REDRAW_PAGE;}
    if(hc_hit(hc_style_btn(),x,y)){s_component_browse=app_settings_home_component();s_view=HOME_COMPONENT;s_save_error=false;return APP_REDRAW_PAGE;}
    return APP_REDRAW_NONE;
}
/// Miniature for the home style picker.
static void custom_preview(uint8_t *fb,EpdRect b) {
    ui_fill_round_rect(fb,b,20,0xf4);ui_draw_control_frame(fb,b,20,0x90);
    const EpdRect big={b.x+22,b.y+22,b.width-44,190};ui_fill_round_rect(fb,big,12,0xff);ui_draw_control_frame(fb,big,12,0x90);
    ui_fill_round_rect(fb,(EpdRect){big.x+14,big.y+14,70,big.height-28},5,0xb0);
    ui_fill_round_rect(fb,(EpdRect){big.x+100,big.y+24,big.width-130,12},5,0x40);ui_fill_round_rect(fb,(EpdRect){big.x+100,big.y+48,big.width-190,12},5,0x70);
    hc_bar(fb,big.x+100,big.y+84,big.width-130,8,55);
    const int w=(b.width-44-12)/2;
    const EpdRect a={b.x+22,b.y+226,w,100},c={b.x+34+w,b.y+226,w,100},d={b.x+22,b.y+340,w,100},e={b.x+34+w,b.y+340,w,100};
    ui_fill_round_rect(fb,a,12,0xff);ui_draw_control_frame(fb,a,12,0x90);ui_fill_round_rect(fb,c,12,0xff);ui_draw_control_frame(fb,c,12,0x90);
    ui_fill_round_rect(fb,d,12,0xff);ui_draw_control_frame(fb,d,12,0x90);ui_fill_round_rect(fb,e,12,0xff);ui_draw_control_frame(fb,e,12,0x90);
    epd_fill_circle(a.x+a.width/2,a.y+50,28,0x30,fb);epd_fill_circle(a.x+a.width/2,a.y+50,18,0xff,fb);
    for(int i=0;i<7;++i){const int bh=14+(i*11)%40;ui_fill_rect_fast((EpdRect){c.x+16+i*((w-32)/7),c.y+80-bh,(w-32)/7-5,bh},0x50,fb);}
    for(int i=0;i<12;++i)ui_fill_rect_fast((EpdRect){d.x+14+(i%4)*((w-28)/4),d.y+16+(i/4)*26,(w-28)/4-6,10},i==5?0x20:0xa0,fb);
    epd_fill_circle(e.x+e.width/2,e.y+50,32,0x58,fb);epd_fill_circle(e.x+e.width/2+12,e.y+50,28,0xff,fb);
}
