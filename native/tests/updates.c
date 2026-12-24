/* Offline tests, linked to SDL3 and (on Windows) WinHTTP. */
#include <assert.h>
#include "../update.c"

Config g_cfg;
static int writes;
void config_save(void) { writes++; }

int main(void)
{
  const char *fixture="{\"assets\":[{\"name\":\"File\"}], \"tag_name\":\"v99.0.2\","
      "\"name\":\"Autumn \\\"Harvest\\\"\", \"body\":\"### Novidades em portugu\\u00eas\\r\\n"
      "- **Op\\u00e7\\u00f5es**\\n### What's new in English\\n- **Options**\\n"
      "### Novedades en espa\\u00f1ol\\n- Opciones\\n### Downloads\\nhide me\"}";
  assert(!parse_release("{\"tag_name\":\"v" HM_NATIVE_VERSION "\"}",&latest));
  assert(!parse_release("{\"tag_name\":\"v1.0.0\"}",&latest));
  assert(!parse_release("{\"tag_name\":\"v99.0.2-rc1\"}",&latest));
  assert(!parse_release("{\"tag_name\":\"v99.0.2\",\"prerelease\":true}",&latest));
  assert(!parse_release("{\"draft\":true,\"tag_name\":\"v99.0.2\"}",&latest));
  assert(!parse_release("{\"tag_name\":\"v99.0.2/evil\"}",&latest));
  assert(!parse_release("{\"tag_name\":\"v99.0.2\",\"body\":\"oops",&latest));
  assert(!update_latest() && !update_prompt_due());
  assert(parse_release(fixture,&latest));
  assert(!strcmp(latest.name,"Autumn \"Harvest\""));
  assert(!strcmp(latest.url,"https://github.com/VoidPassenger/HarvestMoonNativeEdition/releases/tag/v99.0.2"));
  char text[200];
  update_notes(&latest,"pt-BR",text,sizeof text);
  assert(!strcmp(text,"- Opções\n"));
  update_notes(&latest,"es",text,sizeof text);
  assert(!strcmp(text,"- Opciones\n"));
  update_notes(&latest,"de",text,sizeof text);
  assert(!strcmp(text,"- Options\n"));
  SDL_SetAtomicInt(&ready,1);
  assert(update_prompt_due());
  update_dismiss();
  assert(!update_prompt_due() && update_latest());
  for (int i=1;i<=3;i++) {
    advance_reminder();
    assert(update_prompt_due()==(i==3));
  }
  assert(writes==4);
  update_dismiss();
  assert(!update_prompt_due());
  strcpy(latest.version,"99.0.3");
  assert(update_prompt_due());
  puts("Release format, localization and reminders passed.");
}
