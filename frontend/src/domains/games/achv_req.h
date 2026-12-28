/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The requests of the achievements library, one after another on a worker thread; their answers wait
 * until the main thread takes them, so the library itself only ever runs there. Also the pictures. */
#include "rc_client.h"

void achv_req_send(const rc_api_request_t *request, rc_client_server_callback_t cb, void *data, const char *user, const char *hash);
int  achv_req_answers(void);      /* main thread: gives the library what came; how many */
/* The game goes: what is still open is told "no answer" now, and an unlock on its way is finished in the background. */
void achv_req_drop(void);
int  achv_req_offline(void);      /* 1 = the game runs on what the card keeps, the site can't be reached */
/* Pictures (url, path pairs, each a malloc'd string; taken over). They wait until nothing else is to do. */
void achv_req_pictures(char **pairs, int n);
unsigned achv_req_pictures_rev(void);   /* goes up when some came */
