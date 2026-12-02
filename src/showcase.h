#ifndef LEGEND_OF_KILIX_SHOWCASE_H
#define LEGEND_OF_KILIX_SHOWCASE_H

#include "legend_of_kilix.h"
#include "settings.h"
#include "shell.h"

#include <stdbool.h>
#include <stddef.h>

/* Named sample screens: title, slots, settings, pause, play, boss, ... */
size_t lok_showcase_count(void);
const char *lok_showcase_name(size_t index);
/* Fills shell and settings with the sample saves the screens show. */
void lok_showcase_shell(lok_shell *shell, lok_settings *settings);
/* Renders a named sample into the renderer; false for an unknown name. */
bool lok_showcase_render(lok_renderer *renderer, const char *name);

int lok_showcase_snapshot(const char *name, const char *path);
int lok_showcase_demo_test(void);
int lok_showcase_selftest(void);

#endif
