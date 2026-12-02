#ifndef LEGEND_OF_KILIX_APP_H
#define LEGEND_OF_KILIX_APP_H

#include "legend_of_kilix.h"

#include <stdbool.h>

/* The interactive session; returns the process exit status. */
int lok_app_run(const char *requested_scene, bool requested_sequence,
                bool force_cinematic);

#endif
