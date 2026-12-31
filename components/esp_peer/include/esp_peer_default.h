/**
 * ESPRESSIF MIT License
 *
 * Copyright (c) 2025 <ESPRESSIF SYSTEMS (SHANGHAI) CO., LTD>
 *
 * Permission is hereby granted for use on all ESPRESSIF SYSTEMS products, in which case,
 * it is free of charge, to any person obtaining a copy of this software and associated
 * documentation files (the "Software"), to deal in the Software without restriction, including
 * without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense,
 * and/or sell copies of the Software, and to permit persons to whom the Software is furnished
 * to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all copies or
 * substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS
 * FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
 * COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
 * IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
 * CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 *
 */

#pragma once

#include <stdint.h>
#include "esp_peer.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief  Peer default data channel configuration
 */
typedef struct {
    uint16_t cache_timeout;    /*!< Data channel frame keep timeout (unit ms) default: 5000ms if set to 0 */
    uint32_t send_cache_size;  /*!< UDP SCTP packet budget, including headers and padding (default: 100 KiB).
                                    A 1200-byte cache fits one 1172-byte user message. */
    uint32_t recv_cache_size;  /*!< UDP SCTP payload budget (default: 100 KiB; minimum: 1500 bytes).
                                    Ring metadata and the reassembled message are additional. */
} esp_peer_default_data_ch_cfg_t;

/**
 * @brief  Peer default jitter buffer configuration
 */
typedef struct {
    uint16_t cache_timeout;     /*!< Maximum timeout to keep the received RTP packet (unit ms) default: 100ms if set to 0 */
    uint16_t resend_delay;      /*!< Not resend until resend delay reached (unit ms) default: 20ms if set to 0*/
    uint16_t pli_send_interval; /*!< Send RTCP PLI interval (unit ms), default: 0(disabled) */
    uint32_t cache_size;        /*!< Cache size for incoming data channel frame (unit Bytes)
                                     For audio jitter buffer default: 100kB if set to 0
                                     For video jitter buffer default: 400kB if set to 0 */
} esp_peer_default_jitter_cfg_t;

/**
 * @brief  Peer default RTP send and receive configuration
 *
 * @note  Insufficient RTP resources can disable features like packet retransmission and loss reporting
 *        Without these features, packet loss may result in audio glitches and mosaic-like video artifacts
 */
typedef struct {
    esp_peer_default_jitter_cfg_t audio_recv_jitter;  /*!< Audio jitter buffer configuration */
    esp_peer_default_jitter_cfg_t video_recv_jitter;  /*!< Video jitter buffer configuration */
    uint32_t                      send_pool_size;     /*!< Send pool size for outgoing RTP packets (unit Bytes)
                                                           default: 400kB if set to 0 */
    uint32_t                      send_queue_num;     /*!< Maximum queue number to hold outgoing RTP packet metadata info
                                                           default: 256 */
    uint16_t                      max_resend_count;   /*!< Maximum resend count for one RTP packet
                                                           default: 3 times */
} esp_peer_default_rtp_cfg_t;

/**
 * @brief  Peer default transport-wide congestion control configuration
 */
typedef struct {
    bool     enable;        /*!< Enable TWCC. Extra send/receive maps are allocated only when enabled.
                                 Default: off. */
    uint16_t send_period;   /*!< Period to send TWCC RTCP feedback (unit ms).
                                 Default: 200ms if set to 0. */
    uint16_t history_size;  /*!< Send/receive history entry count. Must be a power of two from 32 to 32768.
                                 Default: 256 entries if set to 0. */
} esp_peer_default_twcc_cfg_t;

/**
 * @brief  Peer default configuration (optional)
 */
typedef struct {
    uint16_t                       agent_recv_timeout;    /*!< ICE agent receive timeout setting (unit ms)
                                                               default: 100ms if set to 0
                                                               Some STUN/TURN server reply message slow increase this value */
    esp_peer_default_data_ch_cfg_t data_ch_cfg;           /*!< Configuration of data channel */
    esp_peer_default_rtp_cfg_t     rtp_cfg;               /*!< Configuration of RTP buffer */
    bool                           keep_role;             /*!< Do not reset role to controlling when disconnected */
    bool                           ipv6_support;          /*!< Support IPv6 */
    bool                           tcp_support;           /*!< Support TCP ICE host candidates and TCP data transport */
    uint8_t                        max_candidates;        /*!< Maximum ICE candidates to gather
                                                                Large setting will consume more heap memory
                                                                Defaults is 16 if set to 0 */
    uint8_t                        max_tcp_connections;   /*!< Maximum TCP connections when TCP support is enabled.
                                                               Defaults to 4 if set to 0 */

    uint8_t                        alive_binding_retries; /*!< Max retries for peer keepalive via STUN Binding requests.
                                                               Sent every 6s; if no response after `alive_binding_retries` attempts,
                                                               peer is marked disconnected.
                                                               Default: 5 (0 = use default, 0xFF = disable check). */
    bool                          ice_use_lite_mode;      /**< Enable ICE Lite mode (simplified ICE for always-on servers) */
    bool                          insecure_skip_turn_cert_verify; /*!< INSECURE: skip TURNS (TURN-over-TLS) server certificate
                                                               verification. Only enable for lab/testing against a TURN server
                                                               with a self-signed certificate. On ESP targets this additionally
                                                               requires CONFIG_ESP_TLS_INSECURE=y and
                                                               CONFIG_ESP_TLS_SKIP_SERVER_CERT_VERIFY=y in sdkconfig. */
    esp_peer_default_twcc_cfg_t   twcc_cfg;              /*!< Transport-wide congestion control configuration */
} esp_peer_default_cfg_t;

/**
 * @brief  Get default peer connection implementation
 *
 * @return
 *       - NULL    No default implementation, or not enough memory
 *       - Others  Default implementation
 */
const esp_peer_ops_t *esp_peer_get_default_impl(void);

/**
 * @brief  Prefer DTLS cipher
 *         Takes effect on the next DTLS handshake (stop/reconnect after changing).
 *         AUTO uses mbedTLS default order (ChaCha before AES-GCM when both enabled).
 */
typedef enum {
    ESP_PEER_DTLS_CIPHER_AUTO    = 0,  /*!< mbedTLS default preference list */
    ESP_PEER_DTLS_CIPHER_AES_GCM = 1,  /*!< Force AES-128-GCM only */
    ESP_PEER_DTLS_CIPHER_CHACHA  = 2,  /*!< Prefer ChaCha20-Poly1305, AES-GCM fallback */
} esp_peer_dtls_cipher_pref_t;

/**
 * @brief  Set DTLS cipher preference for the next handshake
 *
 * @return
 *       - 0  On success
 *       - -1 If pref is invalid
 */
int esp_peer_set_dtls_cipher_pref(esp_peer_dtls_cipher_pref_t pref);

#ifdef __cplusplus
}
#endif
