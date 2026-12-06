/* Host stubs for the Metalio E-Ink 4 Plus (metalio47) build of the simulator.
 * Hardware and network services report "unavailable"; panel refresh calls are no-ops because the
 * host shows the framebuffer directly. Pure logic stays in the firmware sources (see build.py).
 */
#include "host.h"
#include "app.h"
#include "sleep.h"
#include "factory_reset.h"
#include "display.h"
#include "display_main_waveform.h"
#include "display_reader_waveform.h"
#include "e0470_epaper_waveform.h"
#include "continuous_du.h"
#include "ble_page_turner.h"
#include "book_cover.h"
#include "book_weread_cover.h"
#include "kiiko_device_sync.h"
#include "metalio_hw.h"
#include "metalio_charger.h"
#include "metalio_jpeg.h"
#include "online_font.h"
#include "read_pico_sd.h"
#include "read_pico_transfer.h"
#include "usb_storage.h"
#include "app_transfer_mode.h"
#include "nvs.h"
#include "ui_nav.h"
#include "ui_kit.h"
#include <string.h>

/* Power, download mode, factory reset: never on the host. */
void app_cancel_download(void){}
bool app_download_active(void){return false;}
esp_err_t app_enter_download(void){return ESP_ERR_NOT_SUPPORTED;}
esp_err_t app_factory_reset(void){return ESP_ERR_NOT_SUPPORTED;}
void app_restart_host(void){}
void app_sleep_discard_media_io(void){}
bool app_sleep_media_pending(void){return false;}
bool app_touch_input_pending(app_ctx_t *ctx){(void)ctx;return false;}
bool usb_storage_active(void){return false;}
void app_transfer_request_cover_wifi(void){}

/* Cloud sync screen: placeholder page, the protocol needs Wi-Fi. */
static void cloud_render(app_ctx_t *c,uint8_t *f){(void)c;ui_clear_page(f);ui_nav_status(f);ui_draw_header(f,"Cloud sync","Mac simulator");ui_text(f,342,480,26,"Not available in the simulator",EPD_DRAW_ALIGN_CENTER,false);}
static app_redraw_t cloud_key(app_ctx_t *c,int k){(void)k;c->request_return=true;return APP_REDRAW_PAGE;}
const app_desc_t app_cloud_sync={.title="Cloud sync",.render=cloud_render,.on_key=cloud_key};
bool kiiko_sync_active(void){return false;}
void kiiko_sync_confirm(void){}
void kiiko_sync_get_status(kiiko_sync_status_t *out){memset(out,0,sizeof(*out));}
esp_err_t kiiko_sync_start(kiiko_sync_role_t role,const kiiko_sync_io_t *io){(void)role;(void)io;return ESP_ERR_NOT_SUPPORTED;}
void kiiko_sync_stop(void){}

/* Bluetooth page turner. */
void ble_pt_cancel_recent(void){}
void ble_pt_reconnect_recent(void){}

/* Front light, haptics, charger. */
unsigned metalio_brightness(void){return 0;}
unsigned metalio_warmth(void){return 0;}
bool metalio_frontlight_enabled(void){return false;}
unsigned metalio_frontlight_position(bool warmth){(void)warmth;return 0;}
void metalio_frontlight_preview_position(unsigned b,unsigned w){(void)b;(void)w;}
void metalio_frontlight_commit(void){}
void metalio_frontlight_restore(void){}
void metalio_frontlight_save(unsigned b,unsigned w){(void)b;(void)w;}
void metalio_frontlight_toggle(void){}
esp_err_t metalio_haptic_click(void){return ESP_ERR_NOT_SUPPORTED;}
bool metalio_haptic_enabled(void){return false;}
void metalio_haptic_set_enabled(bool enabled){(void)enabled;}
esp_err_t metalio_charger_set_fast_charge(bool on){(void)on;return ESP_ERR_NOT_SUPPORTED;}
bool metalio_download_connected(void){return false;}
void metalio_jpeg_cancel(void){}

/* Storage: the Mac folder is always mounted (Data/card). */
bool read_pico_sd_io_ready(void){return true;}
esp_err_t read_pico_sd_start_manual_recovery(void){return ESP_ERR_NOT_SUPPORTED;}
esp_err_t read_pico_sd_start_space_refresh(void){return ESP_OK;}

/* Wi-Fi transfer and online fonts. */
esp_err_t read_pico_transfer_start(const read_pico_transfer_cfg_t *cfg){(void)cfg;return ESP_ERR_NOT_SUPPORTED;}
void read_pico_transfer_stop(void){}
bool read_pico_transfer_try_stop_if_idle(void){return true;}
void online_font_status(online_font_status_t *out){memset(out,0,sizeof(*out));}

/* WeRead cover lookup needs the network. */
void book_weread_cover_cancel(void){}
bool book_weread_cover_choose(unsigned row,unsigned option){(void)row;(void)option;return false;}
void book_weread_cover_focus(unsigned row){(void)row;}
bool book_weread_cover_is_txt(const char *path){(void)path;return false;}
bool book_weread_cover_metadata(const char *p,char *t,size_t tc,char *a,size_t ac){(void)p;(void)t;(void)tc;(void)a;(void)ac;return false;}
bool book_weread_cover_option(unsigned row,unsigned option,book_weread_cover_option_t *out,uint8_t preview[BOOK_WEREAD_PREVIEW_BYTES]){(void)row;(void)option;(void)out;(void)preview;return false;}
bool book_weread_cover_read(const char *p,uint8_t *out,unsigned w,unsigned h){(void)p;(void)out;(void)w;(void)h;return false;}
unsigned book_weread_cover_revision(void){return 0;}
book_weread_cover_row_t book_weread_cover_row(unsigned row){(void)row;book_weread_cover_row_t r;memset(&r,0,sizeof(r));return r;}
uint64_t book_weread_cover_stamp(const char *path){(void)path;return 0;}
esp_err_t book_weread_cover_start(book_weread_path_t *paths,unsigned count){(void)paths;(void)count;return ESP_ERR_NOT_SUPPORTED;}
book_weread_cover_status_t book_weread_cover_status(void){book_weread_cover_status_t s;memset(&s,0,sizeof(s));return s;}

/* Cover caches: the host decodes on demand (cover.m), no RAM/disk cache. */
int book_cover_legacy_sweep_step(void){return 0;}
bool book_cover_shelf_no_artwork(const char *p,const char *t,const char *a,uint64_t size,int64_t modified,bool remember){(void)p;(void)t;(void)a;(void)size;(void)modified;(void)remember;return false;}
bool book_cover_shelf_ram_read(const char *p,const char *t,const char *a,uint64_t size,int64_t modified,bool list,bool fast,book_fast_cover_key_t raster,void *out,size_t capacity,metalio_cover_meta_t *meta){(void)p;(void)t;(void)a;(void)size;(void)modified;(void)list;(void)fast;(void)raster;(void)out;(void)capacity;(void)meta;return false;}
void book_cover_shelf_ram_store(const char *p,const char *t,const char *a,uint64_t size,int64_t modified,uint64_t font_key,bool list,bool fast,book_fast_cover_key_t raster,const uint8_t *pixels,bool white_edge){(void)p;(void)t;(void)a;(void)size;(void)modified;(void)font_key;(void)list;(void)fast;(void)raster;(void)pixels;(void)white_edge;}
bool book_image_xth_dimensions(const char *p,unsigned *w,unsigned *h){(void)p;(void)w;(void)h;return false;}
bool book_image_file_xth_grayscale(const char *p,unsigned w,unsigned h,uint8_t *out){(void)p;(void)w;(void)h;(void)out;return false;}
bool book_png_file_layer_rows(const char *p,unsigned w,unsigned h,bool (*sink)(void *,unsigned,unsigned,const uint8_t *,const uint8_t *),void *context){(void)p;(void)w;(void)h;(void)sink;(void)context;return false;}

/* Panel driving: waveforms and partial-refresh paths do nothing on the host. */
void continuous_du_reset(void){}
void display_main_transition_cover_bands(const EpdRect *bands,unsigned count){(void)bands;(void)count;}
void display_monochrome_content(uint8_t *fb){(void)fb;}
void display_monochrome_frame(uint8_t *fb){(void)fb;}
bool display_page_prepare_begin(void){return false;}
void display_page_prepare_end(bool held){(void)held;}
bool display_pipeline_enabled(void){return false;}
bool display_reader_fast_panels_enabled(void){return false;}
bool display_reader_panel_gray4_prepare(uint8_t *target,EpdRect area){(void)target;(void)area;return false;}
bool display_system_binary_set(bool enabled){(void)enabled;return false;}
bool display_system_navigation_set(bool visible){(void)visible;return false;}
const EpdWaveform *display_settings_scroll_waveform(void){return &E0470_WAVEFORM;}
const EpdWaveform *e0470_settings_motion_waveform(void){return &E0470_WAVEFORM;}
enum EpdDrawError update_display_click_feedback(EpdiyHighlevelState *hl,EpdRect area){(void)hl;(void)area;return 0;}
enum EpdDrawError update_display_image_turn(EpdiyHighlevelState *hl,EpdRect area,e0470_turn_dir_t dir,bool ripple){(void)hl;(void)area;(void)dir;(void)ripple;return 0;}
enum EpdDrawError update_display_main_turn(EpdiyHighlevelState *hl,EpdRect area,e0470_turn_dir_t dir){(void)hl;(void)area;(void)dir;return 0;}
enum EpdDrawError update_display_reader_gray(EpdiyHighlevelState *hl,EpdRect area,display_reader_gray_profile_t profile,bool full){(void)hl;(void)area;(void)profile;(void)full;return 0;}
enum EpdDrawError update_display_settings_list(EpdiyHighlevelState *hl,unsigned list_id,EpdRect area){(void)hl;(void)list_id;(void)area;return 0;}
enum EpdDrawError update_display_text_turn(EpdiyHighlevelState *hl,EpdRect area,e0470_turn_dir_t dir){(void)hl;(void)area;(void)dir;return 0;}
enum EpdDrawError update_display_toc_page(EpdiyHighlevelState *hl){(void)hl;return 0;}

/* ui_tr translates only read-only firmware literals (esp_ptr_in_drom on the device).
 * Host equivalent: the pointer lies in the executable's __TEXT segment (string literals). */
#include <mach-o/getsect.h>
#include <mach-o/ldsyms.h>
bool ui_locale_test_readonly(const void *text){unsigned long size=0;const uint8_t *base=getsegmentdata(&_mh_execute_header,"__TEXT",&size);const uint8_t *p=text;return base&&p>=base&&p<base+size;}
