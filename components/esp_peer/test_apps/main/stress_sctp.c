/* SPDX-License-Identifier: CC0-1.0 */
#include <inttypes.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "stress_sctp.h"

/* 1152 B fits a single DATA chunk in both implementations. Every message
 * carries a per-direction, per-channel sequence and a deterministic body. */
#define SEEN_BITS 4096u
#define TAG "SCTP_STRESS"

typedef struct {
    atomic_uint count, next, duplicate, reordered, corrupt;
} rx_stats_t;

struct stress_sctp {
    esp_peer_handle_t peer;
    int bytes;
    uint16_t sid[2];
    rx_stats_t rx[2];
    uint32_t seen[SEEN_BITS / 32]; /* only the unordered channel can reorder */
    SemaphoreHandle_t stopped;
    atomic_bool started, stop, quit;
    atomic_uint requests;
    int64_t last_check, last_query;
    unsigned last_count[2], last_gaps;
    uint8_t data[];
};

/* Run on the peer loop, outside callbacks. The query logs and resets the
 * transport byte counters; application sequence counters remain cumulative. */
void stress_sctp_query(stress_sctp_t *s)
{
    if (!s->started || s->stop) return;
    int64_t now = esp_timer_get_time();
    if (now - s->last_check < 1000000) return;
    s->last_check = now;
    unsigned a = s->rx[0].count, b = s->rx[1].count;
    unsigned da = a - s->last_count[0], db = b - s->last_count[1];
    unsigned gaps = s->rx[1].next - b;
    bool event = da < 10 || db < 10 || gaps != s->last_gaps;
    s->last_count[0] = a;
    s->last_count[1] = b;
    s->last_gaps = gaps;
    if (!event && s->last_query && now - s->last_query < 10000000) return;
    s->last_query = now;
    ESP_LOGI(TAG, "query ms=%u reliable=%u unordered=%u gaps=%u", (unsigned)(now / 1000), a, b, gaps);
    esp_peer_query(s->peer);
}

/* Track unique arrivals without allocating a history proportional to test
 * duration. Treat anything older than the window as an integrity error. */
static void record(stress_sctp_t *s, int k, uint32_t seq)
{
    rx_stats_t *r = &s->rx[k];
    uint32_t next = r->next;
    if (k == 0) {
        if (seq < next) {
            r->duplicate++;
            return;
        }
        if (seq != next) r->reordered++;
    } else {
        if (seq >= next) {
            if (seq - next >= SEEN_BITS) {
                memset(s->seen, 0, sizeof(s->seen));
            } else {
                for (uint32_t i = next; i <= seq; i++) {
                    uint32_t bit = i % SEEN_BITS;
                    s->seen[bit / 32] &= ~(1u << (bit % 32));
                }
            }
        } else if (next - seq > SEEN_BITS) {
            r->corrupt++;
            return;
        }
        uint32_t bit = seq % SEEN_BITS;
        uint32_t mask = 1u << (bit % 32);
        if (s->seen[bit / 32] & mask) {
            r->duplicate++;
            return;
        }
        s->seen[bit / 32] |= mask;
        if (seq < next) r->reordered++;
    }
    if (seq >= next) r->next = seq + 1;
    r->count++;
}

void stress_sctp_receive(stress_sctp_t *s, const esp_peer_data_frame_t *frame)
{
    if (frame->type == ESP_PEER_DATA_CHANNEL_STRING) {
        if (frame->size == 11 && !memcmp(frame->data, "stress:stop", 11)) s->stop = true;
        if (frame->size == 11 && !memcmp(frame->data, "stress:poll", 11)) s->requests++;
        return;
    }
    int k = frame->stream_id == s->sid[0] ? 0 : 1;
    uint32_t seq;
    if (!s->started || frame->stream_id != s->sid[k] || frame->size != s->bytes) goto bad;
    memcpy(&seq, frame->data, sizeof(seq));
    if (seq >= INT32_MAX) goto bad;
    uint8_t byte = (uint8_t)(seq ^ (seq >> 8) ^ (seq >> 16) ^ (seq >> 24) ^ (0x30 + k));
    for (int i = 4; i < s->bytes; i++) {
        if (frame->data[i] != (uint8_t)(byte + i)) goto bad;
    }
    record(s, k, seq);
    return;
bad:
    s->rx[k].corrupt++;
}

static int send_frame(stress_sctp_t *s, int k, uint8_t *data, int len, bool text)
{
    esp_peer_data_frame_t f = {
        .type = text ? ESP_PEER_DATA_CHANNEL_STRING : ESP_PEER_DATA_CHANNEL_DATA,
        .stream_id = s->sid[k], .data = data, .size = len,
    };
    return esp_peer_send_data(s->peer, &f);
}

/* Control reports use the reliable channel but are not counted as load.
 * A separate producer lets the peer task receive DATA and SACK continuously. */
static void produce(void *arg)
{
    stress_sctp_t *s = arg;
    uint32_t tx[2] = {0}, requests = 0, blocked = 0;
    int k = 0;
    int64_t last_report = 0;
    bool stopped = false;
    while (!s->quit) {
        int64_t now = esp_timer_get_time();
        bool stop = s->stop;
        uint32_t request = s->requests;
        int rc;
        if (!last_report || now - last_report >= 1000000 || stop != stopped || request != requests) {
            char text[256];
            rx_stats_t *a = &s->rx[0], *b = &s->rx[1];
            wifi_ap_record_t ap = {0};
            esp_wifi_sta_get_ap_info(&ap);
            int n = snprintf(text, sizeof(text),
                "stress:%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%d,%u",
                (unsigned)stop, (unsigned)request, (unsigned)(now / 1000), (unsigned)tx[0], (unsigned)tx[1],
                a->count, a->next, a->duplicate, a->reordered, a->corrupt,
                b->count, b->next, b->duplicate, b->reordered, b->corrupt,
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM), ap.rssi, (unsigned)blocked);
            if (n <= 0 || n >= (int)sizeof(text)) break;
            rc = send_frame(s, 0, (uint8_t *)text, n, true);
            if (!rc) {
                last_report = now;
                stopped = stop;
                requests = request;
            }
        } else if (stop) {
            vTaskDelay(1);
            continue;
        } else {
            uint32_t seq = tx[k];
            memcpy(s->data, &seq, sizeof(seq));
            uint8_t byte = (uint8_t)(seq ^ (seq >> 8) ^ (seq >> 16) ^ (seq >> 24) ^ (0x90 + k));
            for (int i = 4; i < s->bytes; i++) s->data[i] = (uint8_t)(byte + i);
            rc = send_frame(s, k, s->data, s->bytes, false);
            if (!rc) {
                tx[k]++;
                k ^= 1;
            }
        }
        if (rc == ESP_PEER_ERR_WOULD_BLOCK) {
            blocked++;
            vTaskDelay(1);
        } else if (rc) {
            ESP_LOGE(TAG, "[UT] FAIL stress_sctp send rc=%d", rc);
            break;
        }
    }
    xSemaphoreGive(s->stopped);
    vTaskDelete(NULL);
}

stress_sctp_t *stress_sctp_create(esp_peer_handle_t peer, int bytes)
{
    if (bytes < 16 || bytes > 1172) return NULL;
    stress_sctp_t *s = calloc(1, sizeof(*s) + bytes);
    if (!s) return NULL;
    s->peer = peer;
    s->bytes = bytes;
    s->stopped = xSemaphoreCreateBinary();
    if (!s->stopped) {
        free(s);
        return NULL;
    }
    return s;
}

int stress_sctp_start(stress_sctp_t *s, const uint16_t sid[2])
{
    if (s->started || sid[0] == sid[1]) return -1;
    memcpy(s->sid, sid, sizeof(s->sid));
    s->last_check = esp_timer_get_time();
    s->started = true;
    if (xTaskCreatePinnedToCore(produce, "stress_tx", 8192, s, 5, NULL, 1) != pdPASS) {
        s->started = false;
        return -1;
    }
    return 0;
}

void stress_sctp_stop(stress_sctp_t *s)
{
    if (!s || !s->started) return;
    s->quit = true;
    xSemaphoreTake(s->stopped, portMAX_DELAY);
    s->started = false;
}

void stress_sctp_destroy(stress_sctp_t *s)
{
    if (!s) return;
    stress_sctp_stop(s);
    vSemaphoreDelete(s->stopped);
    free(s);
}
