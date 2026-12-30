# `peer_demo` Unit Test Guide

Regression and issue verification suite for `esp_peer` (`peer_demo`), covering:

| Scenario | What It Verifies |
| --- | --- |
| `ut_local` (`-mode local`) | On-device dual-peer: **Issue #213** (`1500 ms` DTLS quiet delivery `< 250 ms`) + bidirectional `4 x 4 KB` SCTP burst (no PC needed). |
| `retrans` | **Issues #213 & #214 / old RETRANS**: controlled DTLS client (`a=setup:active`), drops `ClientHello` for `--drop-hs-ms` (`1500`, `4500`, `13800 ms`), verifies retransmits/timeout-reset, post-quiet `0`-retransmit delivery, and `8 KB` SCTP both ways. |
| `controlling` | ESP32 as ICE controlling / SDP offerer + `1500 ms` quiet check + `4 x 8 KB` / `8 KB` bidirectional SCTP. |
| `stun` | STUN-only ICE (`stun:<host>:3478`) + bidirectional `8 KB` SCTP. |
| `turn-udp` | TURN-UDP relay-only (`turn:<host>:3478?transport=udp`) + `8 KB` SCTP; asserts relay pair selected. |
| `turn-tcp` | TURN-TCP relay-only (`turn:<host>:3478?transport=tcp`) + `4 x 8 KB` SCTP; asserts `relayProtocol === 'tcp'`. |
| `turns` | TURNS-TLS relay-only (`turns:<host>:5349?transport=tcp`) + `8 KB` SCTP (requires `CONFIG_ESP_TLS_INSECURE=y` and `CONFIG_ESP_TLS_SKIP_SERVER_CERT_VERIFY=y` in `sdkconfig`; use `--browser-turn-tcp` if browser does not trust local CA). |
| `sctp-drop` | UDP proxy drops `SCTP DATA` packets in both directions (`Browser -> ESP32` and `ESP32 -> Browser`) and verifies gap-SACK + retransmission + byte-exact `4 x 8 KB` / `8 KB` delivery. |
| `ut_local blocking` | A separate producer sends an 8 KiB message with a 1,200-byte TX cache. Stopping the receiver and disconnecting must cancel the next blocked send. |
| `bench` | Bidirectional goodput on one or two ordered reliable channels, with per-channel sequence and payload verification. |
| `stress_sctp` | Sustained simultaneous send/receive on one reliable and one zero-retry channel, with 10-second JSONL samples. Opt-in only. |
| `nack` | Bidirectional `G.711A` RTP audio with proxy dropping inbound & outbound RTP packets, verifying RTCP NACK recovery. |
| `twcc` | Bidirectional `G.711A` audio with TWCC enabled; verifies Chromium TWCC RTCP feedback triggers `on_twcc` (`twcc_cnt > 0`, `twcc_bps > 0`). |
| `remb` | ESP32 sends `H.264` to Chromium (`recvonly` video, TWCC stripped); verifies Chromium `goog-remb` triggers `on_remb` (`remb_cnt > 0`, `remb_bps >= 10000`). |

---

## 1. Set Up PC Environment

1. **Install Node.js (v18+)** and **Python 3 (3.10+)**.
2. **Install Python serial library**:
   ```bash
   pip install pyserial
   ```
3. **Install Node.js / Puppeteer dependencies** in `ut/`:
   ```bash
   cd components/esp_peer/test_apps/ut
   npm install
   ```
   *(If Chromium is already cached in `~/.cache/puppeteer` or installed elsewhere, set `PUPPETEER_SKIP_DOWNLOAD=1` before `npm install` or export `PUPPETEER_EXECUTABLE_PATH=/path/to/chrome`.)*
4. **Start coturn (needed for `stun`, `turn-udp`, `turn-tcp`, `turns`)**:
   Coturn on port `3478` (`5349` for TLS) with `espuser:esppass` can be started using `turn/start_turn.sh` (from `esp-webrtc` `components/pctest/sctp_ut/turn/start_turn.sh`) or any standard coturn container on `--network host`.
5. **Network**: Ensure the PC and ESP32 are on the same Wi-Fi LAN (your AP; do not commit the SSID or password), and TCP port `8080` + UDP ports `3478` / ephemeral ports are reachable on the PC.

---

## 2. Build & Flash `peer_demo` on ESP32-S3

```bash
. ~/esp/idf_v55/esp-idf/export.sh
cd components/esp_peer/test_apps
idf.py set-target esp32s3
idf.py -p /dev/ttyUSB0 build flash
```

---

## 3. Run Unit Tests

### Automated Runner (`ut/test.py`)

```bash
cd components/esp_peer/test_apps

# 1. On-device only (no Wi-Fi / PC browser required)
python3 ut/test.py -port /dev/ttyUSB0 -mode local

# 2. Full basic regression suite (local + retrans + controlling + stun + turn-udp + turn-tcp + sctp-drop + nack)
python3 ut/test.py -port /dev/ttyUSB0 -wifi_ssid <ssid> -wifi_psw <password> -mode all -suite basic

# 3. Sweep all Issue #214 ClientHello drop durations (1.5s, 4.5s, 13.8s)
python3 ut/test.py -port /dev/ttyUSB0 -wifi_ssid <ssid> -wifi_psw <password> -mode pc -scenarios retrans -drop_hs_ms 1500,4500,13800

# 4. Run a single scenario (e.g. turn-tcp or nack or sctp-drop)
python3 ut/test.py -port /dev/ttyUSB0 -wifi_ssid <ssid> -wifi_psw <password> -mode pc -scenarios turn-tcp
```

### SCTP hardware benchmark

From `components/esp_peer/test_apps`, after flashing the test firmware:

```bash
SCTP_SEND_CACHE=8192 SCTP_RECV_CACHE=102400 BENCH_ROUNDS=3 \
  python3 ut/test.py -port /dev/ttyUSB0 -mode pc -scenarios bench \
  -wifi_ssid "$CI_WIFI_SSID" -wifi_psw "$CI_WIFI_PASSWORD" -http_port 0 -recv_timeout_ms 5
```

`-http_port 0` picks a free signaling port. Use a fixed, reachable port if your firewall requires one.
The ESP32-S3 test defaults use a 32-entry UDP receive mailbox and prefer PSRAM for allocations
above 1,024 bytes. Run `idf.py set-target esp32s3` to regenerate a stale test configuration.
For `bench` and `stress_sctp`, modem sleep is disabled during the transfer and the original Wi-Fi power
setting is restored at cleanup. For `bench`, set `BENCH_KEEP_WIFI_PS=1` to measure with the original setting.

- `BENCH_SIZE=1024,8192,32768,65536`, `BENCH_CHANNELS=1,2` and `BENCH_BYTES=131072`
  select the message sizes, active channel counts and **total** bytes per direction.
  The number of messages must divide evenly across channels. When testing both, the browser
  opens two channels once and uses just the first for the one-channel phases.
- `SCTP_SEND_CACHE` and `SCTP_RECV_CACHE` set the device TX and RX budgets in bytes.
  The RX budget must fit a whole message. The default blocking producer can stream through
  a 1,200-byte TX cache; `BENCH_BLOCKING=0` uses the retry API and needs room for all
  padded fragments. The peer loop runs separately so it can receive SACKs.
- `BENCH_ROUNDS` defaults to 1; successive rounds reverse the size order. Keep sessions
  under 180 seconds. For a controlled loss comparison use `BENCH_PROXY=1` and set
  `BENCH_LOSS` to `0`, `1`, `5`, or `10` in separate runs. The proxy drops DTLS application
  datagrams in both directions, including SACKs, only after channel setup.
- Each `type: bench` JSON line gives verified aggregate payload KiB/s. The browser times
  the ESP send request through the final validated message, and its own send through the
  ESP's final receipt. These include control-message latency, not ICE or DTLS setup.
  With a proxy, `espPackets` and `browserPackets` count datagrams observed from each
  endpoint, with corresponding injected drops. These are not Wi-Fi loss measurements.
  Require both the harness result and `[UT] PASS ut_pc`. A failed run should be reset
  before starting another scenario.

### Mixed-channel SCTP stress

From `components/esp_peer/test_apps` with the test firmware flashed, run:

```bash
STRESS_SECONDS=7200 STRESS_LOG="stress_sctp_$(date +%Y%m%d_%H%M%S).jsonl" \
  python3 ut/test.py -port /dev/ttyUSB0 -mode pc -scenarios stress_sctp \
  -wifi_ssid "$CI_WIFI_SSID" -wifi_psw "$CI_WIFI_PASSWORD" -http_port 0 -recv_timeout_ms 5
```

Use `STRESS_SECONDS=40` for a smoke test. The default is 7200 seconds; use a multiple of
10 up to 86400. The runner creates a new log (never overwrites one) and prints the path.
Chrome opens `ut` (ordered, reliable) and `ut2` (unordered, `maxRetransmits: 0`) on one
direct connection. Both endpoints continuously send on both channels without injected
loss or application retries of accepted messages. An S3 send returning `WOULD_BLOCK`
has not been accepted and is retried with the same sequence number.

- For a DTLS cipher comparison, run the same command with `BENCH_CIPHER=chacha`
  and `BENCH_CIPHER=gcm` using distinct log files. The default is `auto`. Both
  `bench` and `stress_sctp` check explicit requests against the negotiated suite
  printed by the board; a fallback or missing confirmation fails the comparison.
  The stress `verification` record includes the negotiated cipher. `bench` times
  each direction separately; `stress_sctp` keeps both active simultaneously.
- `STRESS_SIZE=1152` sets the message size in bytes (16–1172), including a 32-bit
  little-endian sequence number. Each receiver verifies every payload byte against a
  pattern specific to the direction, channel and sequence. The unordered receive
  history covers 4096 sequence numbers; older arrivals count as integrity errors.
- `SCTP_SEND_CACHE=20480`, `SCTP_RECV_CACHE=16384` set S3 cache budgets in bytes.
  `STRESS_BUFFER=8192` is the browser high-water threshold per channel. These defaults
  target simultaneous S3 throughput; increasing the receive window can increase UDP
  burst losses. No fixed traffic rate is imposed.
- The JSONL `timestamp` is Unix time in seconds. Each `stress_sample` includes
  `toChrome` and `toS3` arrays, reliable first. `KiBps` measures verified receiver
  payloads over the interval. `sent`, `received`, `bytes`, `duplicate`, `corrupt`,
  `reordered` and board `blocked` are cumulative. `gaps` counts holes below the
  receive high-water mark; `gapChange` can be negative for late unordered DATA.
  S3 reports arrive about once a second, so sender and receiver snapshots are not
  simultaneous. Do not subtract live counters to infer loss. `statusAgeMs`, connection
  state, RSSI (dBm), internal and PSRAM free bytes help diagnose stalls.
- `peer_query` records collect the board's `esp_peer_query()` output. The peer
  task queries after the first second, then about every 10 seconds, or sooner
  if unordered gaps change or either receive counter grows by fewer than 10
  messages per check. The UART `query ms` field is the board time; JSONL timestamps
  are when the host collects the lines. `Recv` and `ACK` are SCTP TSNs, not
  message counts. `Cached` reports bytes, not the span of TSNs held behind a gap.
  A query resets transport byte counters but not application delivery totals.
- After stopping, the harness drains the browser queues, waits for S3 stop confirmation,
  allows two seconds for late packets and requests a fresh report. `stress_final`
  reconciles all four flows, including lost tails. Final KiB/s uses verified bytes
  divided by the configured load duration; `drainMs` is separate. A successful
  `verification` requires the expected sample count (720 for two hours), browser
  integrity checks and `[UT] PASS ut_pc`. The runner fails on a zero-progress
  interval or two successive intervals below 5% of a flow's peak. Each of the
  four flows is checked independently, even if board telemetry remains healthy.
  Zero-retry loss is reported separately as `missingUnreliable`; require
  `allDelivered: true` for a lossless result, even when the protocol test passes.
- Run `node --test ut/stress_sctp.test.mjs` for the watchdog regression cases.
  For a short on-device recovery check, set `STRESS_SECONDS=40 STRESS_DROP_MS=600`.
  This opt-in mode routes through the harness UDP proxy. Starting at 10 s it
  drops Chrome-to-board DTLS application datagrams at least as large as the
  configured payload for 600 ms, leaving small ACK traffic alone. `dropped`
  counts injected datagram drops, not missing application messages.
  Alternatively use `STRESS_SECONDS=60 STRESS_LOSS=5` to drop a seeded 5% of
  large Chrome datagrams between 10 and 40 seconds (1–25%, at least 40 s total).
  The last 20 seconds are clean unless the watchdog stops the run first.
  Proxy `chromeLarge`, `chromeSmall`, `espLarge`, `espSmall` counters classify
  DTLS application datagrams by size, not decoded SCTP chunk types.

### Manual Mode (`ut/harness.mjs` + ESP32 Serial Console)

1. Start the PC JS harness:
   ```bash
   cd components/esp_peer/test_apps/ut
   node harness.mjs --scenario sctp-drop --port 8080
   ```
2. On the ESP32 serial console (`idf.py monitor`):
   ```text
   esp> stop
   esp> wifi <ssid> <password>
   esp> ut_pc http://<PC_LAN_IP>:8080
   ```
