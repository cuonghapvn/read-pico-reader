"""Build the host engine (build/pico-engine) from firmware UI/reader sources.

Env:
  PICO_SIM_FIRMWARE  firmware tree (default: ./firmware snapshot)
  SIM_BOARD          pico (default, upstream rc97 path) | metalio47
  SIM_VI             1 = Vietnamese profile (KIIKO_VI_PROFILE; metalio47 only)
Board sources follow cmake/board.cmake: boards/<board>/src/<rel> replaces <rel> when it exists.
"""
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
import subprocess, json, runpy, os, sys
r=Path(__file__).resolve().parent;f=Path(os.environ.get('PICO_SIM_FIRMWARE',r/'firmware')).resolve();out=r/'build';out.mkdir(exist_ok=True)
board=os.environ.get('SIM_BOARD','pico');vi=os.environ.get('SIM_VI','')=='1'
if board not in ('pico','metalio47'):sys.exit('SIM_BOARD must be pico or metalio47')
if vi and board!='metalio47':sys.exit('SIM_VI=1 requires SIM_BOARD=metalio47 (same rule as CMakeLists.txt)')
metalio=board=='metalio47'
sources=['SEARCH','apps/app_image.c','apps/app_dashboard.c','apps/app_book.c','apps/book_toc.c','apps/app_files.c','apps/file_tree.c','apps/app_device_settings.c','app/app_registry.c','settings.c','lock_pin_flow.c','lock_pin.c','ui/datamatrix.c','ui/ui_reader_background.c','ui/ui_kit.c','ui/ui_nav.c','ui/ui_gesture.c','ui/ui_quick_menu.c','ui/ui_quick_menu_input.c','ui/ui_click_feedback.c','ui/ui_pinpad.c','ui/ui_acrylic.c','ui/ui_glass.c','ui/ui_wallpaper.c','ui/ui_image_dither.c','ui/ui_text_edit.c','ui/ui_text_input.c','ui/ui_keyboard.c','ui/ui_ime.c','font/ttf_font.c','font/ui_font.c','font/ui_hanzi.c','font/app_font_context.c','book/book_store.c','book/book_progress.c','book/book_history_backup.c','book/book_title.c','book/book_ticket.c','book/book_lock_collage.c','book/book_source.c','book/book_index_cache.c','book/book_txt.c','book/gbk.c','book/book_epub.c','book/book_image_header.c','book/book_cover_auto.c','book/zip_reader.c','book/html_text.c','book/book_layout.c','book/book_cover_jobs.c','book/book_lock_bookmark.c','book/book_excerpt.c','ui/ui_avatar.c','ui/ui_home_clock.c','ui/ui_home_widget.c']
host=['platform.c','engine.c','services.c','cover.m','pin.c']
defs=[]
if metalio:
 # Sources the current metalio47 tree needs on top of the rc97 list (see main/CMakeLists.txt).
 sources+=['setup_state.c','ui/vi_telex.c','LOCALE','apps/file_search.c','book/book_added.c','book/book_library.c','book/book_import.c','book/book_shelf_page_cache.c','book/reader_page_cache.c','book/metalio_cover_cache.c','app/sd_recovery.c']
 host+=['metalio_stubs.c']
 defs+=['-DKIIKO_BOARD_METALIO47=1','-DSIM_METALIO47=1','-DKIIKO_UI_LOCALIZATION=1','-DKIIKO_LOCALE_TEST=1']
 if vi:
  defs+=['-DKIIKO_VI_PROFILE=1']
  # Wave 4 OPDS library page; network through the system libcurl (src/opds_http_host.c).
  sources+=['opds/opds_parse.c','opds/opds_store.c','opds/opds_client.c','opds/opds_ui.c','apps/app_opds.c']
  host+=['opds_http_host.c','kosync_http_host.c']
  # Wave 6a KOSync core + settings page (libcurl transport src/kosync_http_host.c).
  sources+=['kosync/kosync_md5.c','kosync/kosync_core.c','kosync/kosync_xpath.c','kosync/kosync_client.c','kosync/kosync_store.c','kosync/kosync_job.c','apps/app_kosync.c']
  # Wave 5a tools + games page (main/apps/app_fun*.c, logic in main/fun/).
  sources+=['fun/fun_blob.c','fun/fun_store.c','fun/pomodoro.c','fun/habit.c','fun/todo.c','fun/sudoku_gen.c','fun/minesweeper.c','fun/caro_ai.c','fun/nonogram.c','fun/seabattle.c','fun/tictactoe.c','fun/g2048.c','fun/dice.c','notes/notes_store.c','notes/notes_text.c','notes/lock_note.c','notes/lock_extra.c','notes/lock_avatar.c','notes/lock_plate.c','notes/lock_plate_store.c','notes/lock_plate_draw.c','QRCODEGEN','apps/app_fun_notes.c','fun/streak.c','fun/streak_data.c','apps/app_fun_streak.c','app/lunar_vi.c','app/orange_key.c','ui/ui_ai_menu.c','app/vi_prefs.c','app/reader_rotate.c','apps/app_vi_prefs.c','app/system25.c','app/system25_store.c','apps/app_vi_system.c','app/keymap25.c','app/keymap25_store.c','apps/app_vi_keys.c','apps/home_simple.c','apps/home_shelf.c','apps/home_desk.c','apps/home_custom.c','apps/home_custom_store.c','apps/app_fun.c','apps/app_fun_tools.c','apps/app_fun_games.c','apps/app_fun_games2.c','weather/weather.c','weather/weather_store.c','weather/weather_job.c','apps/weather_icons.c','apps/app_fun_weather.c','apps/library_tiles.c','dict/dict.c','apps/dict_ui.c','apps/app_fun_dict.c']
def source_for(name):
 if name=='SEARCH':rel='components/read_pico_search/read_pico_search.c'
 elif name=='LOCALE':rel='components/kiiko_locale/ui_locale.c'
 elif name=='QRCODEGEN':
  # Nayuki qrcodegen as shipped by the espressif/qrcode component (MIT); found in any board build tree.
  hits=sorted(f.glob('build/*/*/source/managed_components/espressif__qrcode/qrcodegen.c'))
  return (hits[0] if hits else f/'missing-qrcodegen.c'),(hits[0].parent if hits else f)
 else:rel='main/'+name
 if name=='apps/app_book.c':return r/'src/book_preview.c',f/'main/apps'
 override=f/'boards'/board/'src'/rel
 return (override if override.exists() else f/rel),(f/rel).parent
incs=[r/'shim',f/'main']+[f/'main'/d for d in ['app','apps','ui','font','book','factory','opds','fun','kosync','notes','ota_vi','weather','dict']]+sorted((f/'components').glob('*/include'))+[f/'components/kiiko_locale']
flags=['-std=gnu11','-O1','-g','-fno-common','-Wno-format','-Wno-unused-value','-Wno-deprecated-declarations','-Wno-incompatible-pointer-types',*defs,'-include',str(r/'shim/host.h')]+[str(x) for p in incs for x in ['-I',p]]
# Host copy of app_book.c without threaded prefetch (src/book_preview.c, git-ignored).
os.environ['PICO_SIM_FIRMWARE']=str(f);runpy.run_path(str(r/'src/prepare_host.py'))
def compile_one(name):
 source,origin=source_for(name)
 if not source.exists():return name,'skip',''
 obj=out/(name.replace('/','_')+'.o')
 extra=[]
 # Firmware sources include ui_locale_format.h only under ESP_PLATFORM; the localized host build needs it too.
 if '-DKIIKO_UI_LOCALIZATION=1' in defs and 'ui_locale_format.h' in source.read_text(errors='ignore'):extra=['-include','ui_locale_format.h']
 res=subprocess.run(['cc',*flags,*extra,'-I',str(origin),'-c',str(source),'-o',str(obj)],capture_output=True,text=True)
 return name,(None if res.returncode else str(obj)),res.stderr if res.returncode else ''
with ThreadPoolExecutor(os.cpu_count() or 4) as pool:results=list(pool.map(compile_one,sources))
objs=[o for _,o,_ in results if o and o!='skip'];failed=[(n,e) for n,o,e in results if not o]
(out/'compile-errors.txt').write_text('\n'.join(name+'\n'+err for name,err in failed))
(out/'objects.json').write_text(json.dumps(objs));(out/'flags.json').write_text(json.dumps(flags))
print('Board',board,'vi' if vi else '','compiled',len(objs),'failed',len(failed))
for name,err in failed:
 lines=err.splitlines(); first=next((x for x in lines if 'error:' in x),lines[0] if lines else '');print(name,first)
if failed:sys.exit(1)
for name in host:
 source=r/'src'/name
 if source.exists():
  obj=out/(name+'.o');extra=['-DSIM_PLATFORM=1'] if name in ['platform.c','cover.m'] else [];subprocess.run(['cc',*flags,*extra,'-c',str(source),'-o',str(obj)],check=True);objs.append(str(obj))
assets=[('builtin_ttf','builtin.ttf'),('ui_hanzi_bin','ui-hanzi.bin'),('lock_4bpp_bin','lock_4bpp.bin'),('loading_4bpp_bin','loading_4bpp.bin'),('reading_md','reading.md'),('display_test_png','display-test.png')]
def asset_path(file):
 # vi profile embeds only the Noto Sans subset (main/CMakeLists.txt); the symbol names stay builtin_ttf.
 if vi and file in ('builtin.ttf','ui.ttf'):return f/'main/assets/vi'/file
 override=f/'boards'/board/'src/main/assets'/file
 return override if override.exists() else f/'main/assets'/file
if vi:assets=[a for a in assets if a[1] not in ('ui-hanzi.bin','display-test.png')]+[('ui_ttf','ui.ttf')]  # wave 18: Be Vietnam Pro UI font
asm=['.section __DATA,__const']
for label,file in assets:
 asm += [f'.globl _binary_{label}_start',f'.globl _binary_{label}_end',f'_binary_{label}_start:',f'.incbin "{asset_path(file)}"',f'_binary_{label}_end:']
(r/'src/assets.S').write_text('\n'.join(asm)+'\n')
obj=out/'assets.o';subprocess.run(['cc','-c',str(r/'src/assets.S'),'-o',str(obj)],check=True);objs.append(str(obj))
subprocess.run(['cc',*objs,'-lz','-lpthread',*(['-lcurl'] if vi else []),'-framework','Cocoa','-framework','ImageIO','-framework','CoreGraphics','-framework','Security','-o',str(out/'pico-engine')],check=True)
(out/'board.json').write_text(json.dumps({'board':board,'vi':vi}))
print(out/'pico-engine')
