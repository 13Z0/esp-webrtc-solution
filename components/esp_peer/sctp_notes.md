# SCTP DataChannel Performance and Tuning

This document reports measured SCTP DataChannel throughput on ESP32, the test environment used for those runs, and how to tune for speed and stability.

---

## 1. ESP32 Performance

All ESP32 numbers below are Wi-Fi LAN runs against Chrome 131. `ESP_PEER_DTLS_CIPHER_AUTO` selects **ChaCha20-Poly1305** on ESP32-S3 and **hardware AES-128-GCM** on ESP32-S31.

### Peak Throughput

| Chip | Cipher | Single-direction peak | Full-duplex sustained (0% loss) | Full-duplex sustained (1% loss) |
| --- | --- | --- | --- | --- |
| ESP32-S3 | ChaCha20-Poly1305 | **1,515 KiB/s TX** / **1,310 KiB/s RX** | **671 KiB/s TX + 516 KiB/s RX** (1.16 MiB/s combined, 60 s; 2 h: **685 + 528 KiB/s**) | **683 KiB/s TX + 477 KiB/s RX** (1.13 MiB/s combined, 60 s) |
| ESP32-S31 | HW AES-128-GCM | **2,147 KiB/s TX** / **1,788 KiB/s RX** | **775 KiB/s TX + 599 KiB/s RX** (1.34 MiB/s combined, 60 s) | **817 KiB/s TX + 570 KiB/s RX** (1.35 MiB/s combined, 60 s) |

### ESP32-S3

Single-direction, 1 MiB per direction, 1 ordered reliable channel, `v1.7.0` (`auto` → ChaCha20-Poly1305):

| Message Size | TX (`72 KiB` / `100 KiB`) | RX (`72 KiB` / `100 KiB`) |
| --- | ---: | ---: |
| 1 KiB | **1,358.1–1,382.1 / 1,322.7 KiB/s** | **1,239.4–1,258.6 / 1,215.6 KiB/s** |
| 8 KiB | **1,484.5–1,515.0 / 1,417.3 KiB/s** | **1,256.0–1,287.7 / 1,310.0 KiB/s** |
| 32 KiB | **1,434.0–1,445.3 / 1,416.5 KiB/s** | **1,191.0–1,194.9 / 1,300.7 KiB/s** |
| 64 KiB | **1,303.3–1,311.0 / 1,424.0 KiB/s** | **1,235.8–1,253.2 / 1,266.9 KiB/s** |

Full-duplex (`TX=20 KiB / RX=16 KiB`, 1,152 B payload, 1 reliable + 1 zero-retry channel):

| Mode | S3 → Chrome (rel / unrel) | Chrome → S3 (rel / unrel) | Combined | Delivery |
| --- | ---: | ---: | ---: | --- |
| **60 s, 0% loss** | **335.3 / 335.3 KiB/s** | **262.1 / 253.8 KiB/s** | **1,186.5 KiB/s** | 100% (0 missing) |
| **60 s, 1% loss** | **341.7 / 341.7 KiB/s** | **242.3 / 234.6 KiB/s** | **1,160.3 KiB/s** | 0 reliable lost (105 unrel / 105 drops) |
| **2-hour soak, 0% loss** | **342.5 / 342.5 KiB/s** | **268.9 / 259.3 KiB/s** | **1,213.1 KiB/s** | 8.33 GiB; 0 reliable lost, 7 unrel lost (Wi-Fi) |

All runs passed with 0 corrupt, duplicate, or reordered messages.

### ESP32-S31

Single-direction, 1 MiB per direction, 1 ordered reliable channel, `v1.7.0` (`auto` → hardware AES-128-GCM):

| Message Size | TX (`72 KiB` / `100 KiB`) | RX (`72 KiB` / `100 KiB`) |
| --- | ---: | ---: |
| 1 KiB | **1,782.7–1,805.4 / 1,817.2 KiB/s** | **1,380.2–1,433.6 / 1,398.7 KiB/s** |
| 8 KiB | **2,146.3–2,147.2 / 2,035.4 KiB/s** | **1,617.7–1,736.2 / 1,702.7 KiB/s** |
| 32 KiB | **2,093.6–2,136.9 / 2,076.2 KiB/s** | **1,760.4–1,771.6 / 1,787.7 KiB/s** |
| 64 KiB | **1,710.1–1,775.0 / 2,046.8 KiB/s** | **1,677.0–1,746.8 / 1,763.1 KiB/s** |

60 s full-duplex (`TX=20 KiB / RX=16 KiB`, 1,152 B payload, 1 reliable + 1 zero-retry channel):

| Cipher / Mode | S31 → Chrome (rel / unrel) | Chrome → S31 (rel / unrel) | Combined | Delivery |
| --- | ---: | ---: | ---: | --- |
| **HW AES-128-GCM, 0% loss** | **387.2 / 387.2 KiB/s** | **305.0 / 293.7 KiB/s** | **1,373.1 KiB/s** | 100% (0 missing) |
| **HW AES-128-GCM, 1% loss** | **408.6 / 408.5 KiB/s** | **290.8 / 279.4 KiB/s** | **1,387.3 KiB/s** | 0 reliable lost (114 unrel / 130 drops) |
| ChaCha20 (forced, 0% loss) | 265.1 / 265.1 KiB/s | 206.0 / 199.7 KiB/s | 936.0 KiB/s | 100% (0 missing) |

---

## 2. ESP32 Test Environment

| Item | ESP32-S3 | ESP32-S31 |
| --- | --- | --- |
| CPU | 240 MHz | 320 MHz |
| PSRAM | 8 MB Octal @ 80 MHz | 16 MB Octal @ 200 MHz |
| ESP-IDF | v5.5.5 | v6.2-dev |
| Default cipher | ChaCha20-Poly1305 | HW AES-128-GCM |
| Link | Wi-Fi LAN | Wi-Fi LAN |
| Browser | Chrome 131 | Chrome 131 |
| Wi-Fi power | Modem sleep off during transfer | Modem sleep off during transfer |
| Single-direction | 1 MiB per direction, 1 ordered reliable channel, `TX=72 KiB / RX=100 KiB` | Same |
| Full-duplex | 2 hours, `TX=20 KiB / RX=16 KiB`, 1,152 B, 1 reliable + 1 zero-retry | 60 s, same cache and payload |

Cipher A/B runs used 1 MiB, 1 channel, and identical `sdkconfig` / cache settings. Reproduce with `components/esp_peer/test_apps` (`bench` / `stress_sctp`); see [Quick Verification](#4-quick-verification).

---

## 3. How to Tune Performance

Three layers matter most: DTLS cipher, `sdkconfig` network/crypto settings, and SCTP cache size. Apply only what your RAM and flash budget allow.

### 3.1 Choose the DTLS Cipher

Hardware-aware default (`ESP_PEER_DTLS_CIPHER_AUTO`) prefers HW AES-128-GCM on ESP32-S31/P4 and ChaCha20-Poly1305 on ESP32-S3 (when compiled in), with fallback between both suites.

| Chip | Faster suite | Measured gain vs the other suite |
| --- | --- | --- |
| ESP32-S3 (no HW AES-GCM) | ChaCha20-Poly1305 | **+17% to +25% TX**, **+14% to +37% RX** vs AES-128-GCM; RX over **10×** vs legacy AES-256-CBC-SHA |
| ESP32-S31 (HW AES-GCM) | HW AES-128-GCM | **+40% to +61%** vs ChaCha20-Poly1305 |

ESP32-S3 cipher A/B (1 MiB, 1 ch):

| Message Size | ChaCha20 TX / RX (KiB/s) | AES-128-GCM TX / RX (KiB/s) |
| --- | ---: | ---: |
| 1 KiB | **1,335.8 / 1,212.4** | 1,071.1 / 995.4 |
| 8 KiB | **1,226.9 / 1,245.1** | 1,035.6 / 909.0 |
| 32 KiB | **1,204.0 / 1,185.1** | 1,027.1 / 1,040.9 |
| 64 KiB | **1,122.8 / 1,182.5** | 956.9 / 1,007.8 |

ESP32-S31 cipher A/B (1 MiB, 1 ch):

| Message Size | HW AES-128-GCM TX / RX (KiB/s) | ChaCha20 TX / RX (KiB/s) |
| --- | ---: | ---: |
| 1 KiB | **1,710.1 / 1,367.5** | 1,060.6 / 958.7 |
| 8 KiB | **1,533.4 / 1,591.5** | 1,029.7 / 1,064.1 |
| 32 KiB | **1,574.9 / 1,591.1** | 1,029.0 / 1,066.8 |
| 64 KiB | **1,419.1 / 1,609.6** | 1,010.0 / 1,068.6 |

Override the preference before the DTLS handshake if needed:

```c
#include "esp_peer_default.h"

// Default: HW AES-128-GCM first on S31/P4, ChaCha20-Poly1305 first on S3
esp_peer_set_dtls_cipher_pref(ESP_PEER_DTLS_CIPHER_AUTO);

// Or force a specific suite (takes effect on the next connection):
esp_peer_set_dtls_cipher_pref(ESP_PEER_DTLS_CIPHER_CHACHA);
esp_peer_set_dtls_cipher_pref(ESP_PEER_DTLS_CIPHER_AES_GCM);
```

- **ESP32-S3 (`sdkconfig`):** Enable ChaCha20-Poly1305 so `AUTO` selects it. Standard ECDSA/RSA WebRTC certificates work as-is.
  ```ini
  CONFIG_MBEDTLS_CHACHA20_C=y
  CONFIG_MBEDTLS_CHACHAPOLY_C=y
  CONFIG_MBEDTLS_POLY1305_C=y   # Required on ESP-IDF v5.5 (not needed on v6.x)
  ```
- **ESP32-S31 (`sdkconfig`):** Enable hardware AES-GCM and internal mbedTLS memory so `AUTO` selects HW AES-128-GCM:
  ```ini
  CONFIG_MBEDTLS_HARDWARE_GCM=y
  CONFIG_MBEDTLS_INTERNAL_MEM_ALLOC=y
  CONFIG_MBEDTLS_COMPILER_OPTIMIZATION_SIZE=y
  ```
- Confirm the suite in the connection log:
  ```text
  DTLS: Negotiated DTLS ciphersuite: TLS-ECDHE-ECDSA-WITH-CHACHA20-POLY1305-SHA256
  ```
  or on ESP32-S31:
  ```text
  DTLS: Negotiated DTLS ciphersuite: TLS-ECDHE-ECDSA-WITH-AES-128-GCM-SHA256
  ```

### 3.2 Tune `sdkconfig`

Start with the **High** rows. Larger UDP mailboxes, AMPDU windows, dynamic Wi-Fi buffers, IRAM hot paths, a 1000 Hz tick, and keeping small/DTLS allocations in internal RAM cut burst drops and per-packet latency.

| Kconfig Option | ESP-IDF Default | Recommended (S3 / S31) | Speed / Stability Benefit | Cost / Trade-off |
| --- | --- | --- | --- | --- |
| `CONFIG_LWIP_UDP_RECVMBOX_SIZE` | `6` | `32` (S3) / `64` (S31) | **High** — prevents UDP drops during browser bursts | Tiny RAM (~few hundred bytes) |
| `CONFIG_LWIP_TCPIP_RECVMBOX_SIZE` | `32` | `32` (S3) / `64` (S31) | Medium — smoother bursts on fast links | Tiny RAM |
| `CONFIG_ESP_WIFI_RX_BA_WIN` | `6` | `16` | **High** — better Wi-Fi AMPDU aggregation | Increases Wi-Fi RX buffer use |
| `CONFIG_ESP_WIFI_TX_BA_WIN` | `6` | `16` | **High** — higher burst TX efficiency | Slightly higher Wi-Fi TX RAM |
| `CONFIG_ESP_WIFI_DYNAMIC_RX_BUFFER_NUM` | `32` | `64` (S3) / `128` (S31) | **High** — headroom for full-duplex bursts | ~1.6 KiB per buffer if allocated |
| `CONFIG_ESP_WIFI_DYNAMIC_TX_BUFFER_NUM` | `32` | `64` | Medium–High — keeps TX pipeline fed | Internal RAM under sustained bursts |
| `CONFIG_ESP_WIFI_STATIC_RX_BUFFER_NUM` | `10` | `10` (S3) / `16` (S31) | Medium — reduces alloc stalls under load | ~1.6 KiB **permanent** internal RAM per buffer |
| `CONFIG_LWIP_IRAM_OPTIMIZATION` | `n` | `y` | **High** — cuts socket send latency sharply | Uses extra IRAM (~tens of KiB) |
| `CONFIG_ESP_WIFI_IRAM_OPT` / `RX_IRAM_OPT` | `y` | `y` | High — avoids flash cache misses in Wi-Fi ISR | Uses IRAM |
| `CONFIG_MBEDTLS_AES_USE_INTERRUPT` | `y` | `n` | Medium — removes per-packet AES interrupt overhead | Higher CPU occupancy during crypto bursts |
| `CONFIG_MBEDTLS_INTERNAL_MEM_ALLOC` | `y` | `y` | **High (S31)** — avoids PSRAM DMA bounce copies | Uses internal RAM for DTLS buffers |
| `CONFIG_MBEDTLS_COMPILER_OPTIMIZATION_SIZE` | `y` | `y` (on S31) | Prevents I-cache thrash on S31 (`-O2` regressed GCM) | Slightly smaller crypto code size |
| `CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL` | `16384` | `1024` | Keeps internal RAM free for Wi-Fi DMA and DTLS | Pushes >1 KiB buffers to PSRAM (slower CPU access) |
| `CONFIG_COMPILER_OPTIMIZATION_PERF` | `n` | `y` | Medium — faster SCTP/protocol loops | Larger binary size |
| `CONFIG_FREERTOS_HZ` | `100` | `1000` | Medium — 1 ms timer/retry granularity | Slightly higher tick overhead |
| `CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ` | `160` | `240` (S3) / `320` (S31) | **High** — crypto and networking scale with clock | Higher active power consumption |

Disable modem sleep (`esp_wifi_set_ps(WIFI_PS_NONE)`) only during active high-throughput bulk transfers, then restore the normal power mode.

### 3.3 Balance SCTP Cache Size

Set `send_cache_size` / `recv_cache_size` in `esp_peer_default_data_ch_cfg_t`:

| Profile | `send_cache_size` | `recv_cache_size` | Best For | Typical Behavior |
| --- | ---: | ---: | --- | --- |
| Low RAM / mixed traffic | `20,480` (20 KiB) | `16,384` (16 KiB) | Full-duplex `~1 KiB` messages, tight heap | Stable 2h+ full-duplex; S3: ~685/528 KiB/s, S31: ~803/620 KiB/s |
| Balanced burst | `20,480`–`32,768` | `65,536`–`102,400` | Occasional large messages (`8–64 KiB`) | High RX speed; fits full large messages on receive |
| Max single-direction | `73,728`–`102,400` | `102,400` | Peak `32–64 KiB` bulk transfers | S3: ~1.12–1.34 MiB/s; S31: ~1.49–1.76 MiB/s E2E |

---

## 4. Quick Verification

From `components/esp_peer/test_apps`:

```bash
cd components/esp_peer/test_apps

# Single-direction throughput (ChaCha20 on S3, GCM on S31)
BENCH_CIPHER=chacha BENCH_BYTES=1048576 SCTP_SEND_CACHE=73728 SCTP_RECV_CACHE=102400 \
  python3 ut/test.py -port /dev/ttyUSB0 -mode pc -scenarios bench \
  -wifi_ssid <SSID> -wifi_psw <PASSWORD> -http_port 0 -recv_timeout_ms 5

# Full-duplex mixed-channel stress (default 7200 s = 2 hours)
STRESS_SECONDS=7200 STRESS_LOG=stress_sctp.jsonl \
  python3 ut/test.py -port /dev/ttyUSB0 -mode pc -scenarios stress_sctp \
  -wifi_ssid <SSID> -wifi_psw <PASSWORD> -http_port 0 -recv_timeout_ms 5
```
