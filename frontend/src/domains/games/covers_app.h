/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Covers: the app that gets covers, names and details for the games and always
 * shows how far it is (DOMAIN_COVERS, beside Save states in Games; docs/covers-app-mock.html). */
#include "core/screen.h"

const screen_vtable_t *covers_app_vtable(void);
/* Opens it on its first page, the one with the progress. */
void covers_open(app_ctx_t *ctx);
/* The same with that system focused: A gets what it lacks. While a job exists its progress shows. */
void covers_open_system(app_ctx_t *ctx, const char *folder);
