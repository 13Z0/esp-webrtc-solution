/* SPDX-License-Identifier: CC0-1.0 */
#pragma once

#include "esp_peer.h"

typedef struct stress_sctp stress_sctp_t;

stress_sctp_t *stress_sctp_create(esp_peer_handle_t peer, int bytes);
int stress_sctp_start(stress_sctp_t *test, const uint16_t sid[2]);
void stress_sctp_receive(stress_sctp_t *test, const esp_peer_data_frame_t *frame);
void stress_sctp_query(stress_sctp_t *test);
void stress_sctp_stop(stress_sctp_t *test);
void stress_sctp_destroy(stress_sctp_t *test);
