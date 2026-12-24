/* cc -std=c11 -I native -I <SDL3/include> native/tests/diary.c native/diary.c */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "config.h"

Config g_cfg;
void config_preview(bool active) { (void)active; }

static void helper_arrival(void)
{
  static uint8_t disk[0x4000], quick[DIARY_OPTIONS_SIZE];
  config_diary_begin();
  g_cfg.farm_helper=true;
  config_helper_changed(false,false); /* enabled at creation */
  assert(config_helper_ready());
  config_diary_write(disk,0);
  config_diary_load(disk,1);
  assert(!g_cfg.farm_helper);
  g_cfg.farm_helper=true;
  config_helper_changed(false,true);
  assert(!config_helper_ready());
  config_device_settings();
  config_diary_snapshot(quick);

  config_diary_load(disk,0);
  assert(config_helper_ready());
  config_diary_load(disk,1);
  assert(g_cfg.farm_helper && g_cfg.helper_move_in);
  g_cfg.helper_move_in=false; /* woke up without saving */
  config_helper_changed(true,true);
  config_device_settings();
  config_diary_load(disk,1);
  assert(g_cfg.helper_move_in);
  g_cfg.helper_move_in=false;
  config_diary_write(disk,1);
  config_diary_resume(quick);
  assert(g_cfg.helper_move_in);
  config_diary_load(disk,1);
  assert(config_helper_ready());
  g_cfg.farm_helper=false;
  config_helper_changed(true,true);
  g_cfg.farm_helper=true;
  config_helper_changed(false,true);
  assert(g_cfg.helper_move_in);
  g_cfg.farm_helper=false;
  config_helper_changed(true,true);
  config_device_settings();
  config_diary_load(disk,1);
  assert(!g_cfg.farm_helper && !g_cfg.helper_move_in);
  config_diary_end();
}

int main(void)
{
  static uint8_t ram[0x4000], quick[DIARY_OPTIONS_SIZE], saved[sizeof ram];
  strcpy(g_cfg.tool_order,"ABCDEFGHIJKLMNOPQRSTUVWX");
  helper_arrival();
  g_cfg.volume=70;
  config_diary_load(ram,0);
  g_cfg.farm_helper=g_cfg.goddess=g_cfg.expanded_shed=true;
  g_cfg.money=g_cfg.infinite_stones=true;
  g_cfg.farm_expansion=2;
  g_cfg.tool_level=2;
  g_cfg.endurance=ENDURANCE_75;
  g_cfg.weather=WEATHER_NO_STORMS;
  g_cfg.volume=53;
  strcpy(g_cfg.tool_order,"BACDEFGHIJKLMNOPQRSTUVWX");
  const Config *prefs=config_device_settings();
  assert(prefs->volume==53 && !prefs->money && !prefs->farm_helper && prefs->tool_order[0]=='A');
  config_diary_snapshot(quick);
  memcpy(saved,ram,sizeof ram);

  config_diary_load(ram,1);
  assert(!g_cfg.money && !g_cfg.farm_helper && g_cfg.tool_level==0 && g_cfg.volume==53);
  assert(g_cfg.tool_order[0]=='A');
  g_cfg.freeze_clock=true;
  g_cfg.tool_level=1;
  config_diary_write(ram,1);
  assert(!memcmp(ram,saved,DIARY_OPTIONS_BASE+DIARY_OPTIONS_SIZE));
  memcpy(saved,ram,sizeof ram);

  for (int i=0;i<5;i++) {
    config_diary_load(ram,0);
    assert(g_cfg.goddess && g_cfg.farm_helper && g_cfg.expanded_shed && g_cfg.money);
    assert(g_cfg.infinite_stones && g_cfg.farm_expansion==2 && !g_cfg.freeze_clock);
    assert(g_cfg.tool_order[0]=='B' && g_cfg.tool_level==2);
    assert(g_cfg.endurance==ENDURANCE_75 && g_cfg.weather==WEATHER_NO_STORMS);
    config_diary_load(ram,1);
    assert(g_cfg.freeze_clock && g_cfg.tool_level==1 && !g_cfg.money);
  }
  config_diary_resume(quick);
  assert(g_cfg.money && !g_cfg.freeze_clock);
  g_cfg.money=false;
  config_device_settings();
  config_diary_legacy_state(ram,1);
  assert(g_cfg.freeze_clock);
  g_cfg.tool_level=0;
  config_device_settings();
  config_diary_begin();
  g_cfg.money=true;
  config_device_settings();
  config_diary_end();
  assert(!memcmp(saved,ram,sizeof ram));
  assert(!g_cfg.money && !g_cfg.tool_level && g_cfg.volume==53);

  ram[DIARY_OPTIONS_BASE+11]^=1; /* damaged extension */
  config_diary_load(ram,0);
  assert(!g_cfg.money && !g_cfg.farm_helper);
  ram[0x102f]++; /* an external game has replaced the second diary */
  config_diary_load(ram,1);
  assert(!g_cfg.freeze_clock);
  puts("Diary isolation, legacy saves and snapshots passed.");
}
