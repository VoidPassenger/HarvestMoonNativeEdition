/* i18n.h — the native build's localized interface text
 * (i18n.c). English is the source: T("...") gives the chosen language's
 * version, or the English when there is none. */
#pragma once

const char *T(const char *english);
void i18n_set(const char *code);        /* en, es, it, pt-BR, fr, de, ru */
