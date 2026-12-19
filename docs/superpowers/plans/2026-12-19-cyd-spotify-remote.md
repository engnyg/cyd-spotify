# CYD Spotify 遙控器 實作計畫

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 在 ESP32-2432S028R（雙 USB 版 CYD）上做出一個 Spotify 觸控遙控器。功能包括正在播放、瀏覽資料庫、注音詞語搜尋、切換裝置和設定，全部透過官方 Web API 遙控使用者的手機。

**Architecture:** PlatformIO + Arduino-ESP32 3.x。
- **兩個 FreeRTOS 工作**：
  - UI 工作：跑在 core 1 的 Arduino `loop()` 裡，負責 LVGL 和觸控。
  - Net 工作：跑在 core 0，負責 WiFi、TLS、JSON、圖片和輪詢。
  - 兩者之間用 `Command`／`Event` 佇列溝通。
- **純邏輯放在 `lib/core` 和 `lib/zhuyin`**：PKCE、token 規則、重試規則、JSON 轉 model、注音引擎都在這裡。它們不依賴 Arduino，可以用 `native` 環境在電腦上跑單元測試。
- **跟硬體有關的程式放在 `src/`**。

**Tech Stack:**
- 建置：PlatformIO 6.1.18 + pioarduino `platform-espressif32`（stable）
- 函式庫：LVGL 9.x、LovyanGFX 1.x、ArduinoJson 7.x
- 測試：Unity（電腦上用 MSYS2 ucrt64 的 g++）
- 產生工具：Python 3（stdlib）、Node + `lv_font_conv`

**Spec:** `docs/superpowers/specs/2026-12-19-cyd-spotify-remote-design.md`（以下稱「spec」）。畫面以 `docs/superpowers/specs/assets/2026-12-19-cyd-screens-v3.html` 為準。

## Global Constraints

**硬體**
- 預設環境是 `cyd2usb`（ST7789 + 反色），另有 `cyd`（ILI9341）。螢幕橫向 320×240。
- 腳位：
  - 螢幕：SCLK 14、MOSI 13、MISO 12、CS 15、DC 2、背光 21（PWM）
  - 觸控 XPT2046：CLK 25、MOSI 32、MISO 39、CS 33、IRQ 36，用獨立的 SPI
- 沒有 PSRAM。同時跑 TLS、LVGL 和封面解碼時，最低剩餘 heap 必須 ≥ 30 KB。同一時間只能有一條 TLS 連線。
- Flash：單一 factory app 分割區約 3.8 MB，加 nvs 24 KB 和 phy_init。**不做 OTA。**

**Spotify**
- 只用使用者自己的 Client ID。**禁止**用 librespot、cspot 或 Spotify 桌面版的 Client ID。
- Redirect URI 固定是 `http://127.0.0.1:8989/login`。
- Scopes 固定是 `user-read-playback-state user-modify-playback-state user-read-currently-playing user-read-recently-played playlist-read-private playlist-read-collaborative user-library-read user-library-modify`。
- Token：
  - access token 在到期前 90 秒更新。
  - refresh token 有效 180 天，到期前 14 天開始提醒。
  - 日期一律用台北時區（`CST-8`）顯示。
- 429：照 `Retry-After` 等待，最多 30 秒。但 `reason == "QUOTA_EXCEEDED"` 時不重試，要停到 `Retry-After` 時間到。
- 搜尋：`type=track,artist,album,playlist&limit=10&market=from_token`。

**輪詢與省電**
- 輪詢間隔：亮且播放中 3 s、亮且暫停 5 s、調暗 15 s、背光關閉 60 s。
- 省電：暫停而且閒置 3 分鐘調暗到 10%，10 分鐘關背光。播放中維持常亮。調暗時的第一次觸碰只用來喚醒螢幕。

**介面**
- 只有繁體中文。圖示用 Material Icons，**禁止 emoji**。
- 底色 `#121212`、面板 `#1e1e1e`、強調色 `#1ed760`、次要文字 `#b3b3b3`、更次要的文字 `#8a8a8a`。
- 字型：中日韓 16 px、2 bpp、壓縮，作為所有字型的後備；英文 12／14／18／18 粗體；圖示 22／28 px。
- **UI 工作絕不做網路 I/O。**

**檔案與資料**
- 產生的字型和字典直接提交進 repo。
- 下載的原始檔放在 `.downloads/<名稱>/`（gitignored）。讀這些檔案的 Python 一律用 `python -I` 執行。
- 機密檔案不進 git：`.secrets/` 和 `include/secrets.h`。

**畫面文案（照抄）**
- 「沒有播放中的裝置」
- 「這個操作需要 Premium」
- 「Spotify 忙碌中，{N} 秒後再試」
- 「離線，重新連線中…」
- 「沒有正在播放」／「選擇裝置」
- 「這個歌單只能整個播放」
- 「看不到你的手機？在手機上打開 Spotify 隨便播一首，再按右上角重新整理」
- 「登入將於 {YYYY-MM-DD} 到期」
- 「需要重新登入」
- 「看到無法連線時，把網址列整串複製下來，貼回這裡」

## Review Focus

這五項 spec 沒有明講，但最可能害到使用者。每一項都已經在負責的 task 裡加了測試：
1. **混合語言的超長歌名**（中日韓、拉丁字母、emoji 混在一起）：截斷時不能切在 UTF-8 多位元組字元的中間，emoji 顯示成 □。測試在 Task 7（`truncate_utf8`）。
2. **使用中手機從 Spotify 消失**：任何控制都會收到 `404 NO_ACTIVE_DEVICE`，要提示「沒有播放中的裝置」，不能當機也不能一直重試。測試在 Task 5（`decide` 遇到 404 加 NO_ACTIVE_DEVICE）。
3. **WiFi 斷線後，keep-alive 的連線已經失效**：第一次請求會遇到傳輸錯誤，要重新連線再試一次，不能直接報錯。測試在 Task 5（status 0 且連線是重複使用的）。
4. **貼回來的網址格式五花八門**：只貼了 query、前後有空白、經過 URL 編碼、`error=access_denied`、貼成另一次登入的網址（state 不符）。每一種都要給出明確的錯誤。測試在 Task 4。
5. **Refresh token 輪替**：有新 token 就馬上換掉舊的；沒有就保留舊的；收到 `invalid_grant` 就進入重新登入畫面。測試在 Task 5。

## 需要下載的東西（執行前要先取得使用者同意）

| 項目 | 來源 | 約略大小 | 用途 |
|---|---|---|---|
| pioarduino platform-espressif32（stable）+ 工具鏈 | 由 `pio` 自動安裝 | ~1 GB | 編譯 ESP32 |
| LVGL 9.x、LovyanGFX 1.x、ArduinoJson 7.x | PlatformIO Registry | ~30 MB | 函式庫 |
| `lv_font_conv` | npm（`npx`） | ~20 MB | 產生字型 |
| `NotoSansCJKtc-Regular.otf`、`NotoSansCJKtc-Bold.otf` | github.com/notofonts/noto-cjk（`Sans/OTF/TraditionalChinese/`） | 各約 16 MB | 中日韓與英文字型（SIL OFL） |
| `MaterialIcons-Regular.ttf` + `.codepoints` | github.com/google/material-design-icons（`font/`） | ~400 KB | 圖示（Apache 2.0） |
| McBopomofo 原始碼（`git clone --depth 1`） | github.com/openvanilla/McBopomofo | ~50 MB | 注音字表與詞庫；先確認授權 |

## 檔案結構

```
platformio.ini            envs: cyd2usb（預設）、cyd、native
partitions.csv
include/lv_conf.h
include/app_config.h      所有常數：redirect URI、scopes、輪詢間隔、文案、顏色
include/secrets.h.example 開發用的 WiFi（真的檔案 gitignored）
lib/core/src/             純邏輯，電腦上可測
  utf8.h/.cpp  pkce.h/.cpp  callback_url.h/.cpp  token_state.h/.cpp
  retry_policy.h/.cpp  timing_policy.h/.cpp  playback_clock.h/.cpp
  models.h  parse.h/.cpp
lib/zhuyin/src/           syllable.h/.cpp  dict.h/.cpp  engine.h/.cpp
src/main.cpp
src/hw/      display.h/.cpp（LovyanGFX + LVGL 接合、背光）  touch_calib.h/.cpp
src/sys/     storage.h/.cpp（NVS）  wifi_mgr.h/.cpp  portal.h/.cpp  https.h/.cpp
src/spotify/ auth.h/.cpp  api.h/.cpp
src/app/     commands.h  events.h  backend.h/.cpp  images.h/.cpp
src/ui/      theme.h/.cpp  router.h/.cpp  widgets.h/.cpp（toast、橫幅、清單列、頂部列）
             now_playing.cpp  drawer.cpp  library.cpp  detail.cpp  keyboard.cpp
             search.cpp  devices.cpp  settings.cpp  setup_screens.cpp  screens.h
assets/fonts/*.c  assets/dict/zhuyin_dict.c  assets/charset.txt  assets/LICENSES.md
tools/       test.ps1  charset.py  gen_fonts.py  build_dict.py  spotify_login.py  record_fixtures.py
test/        test_<名稱>/test_main.cpp  fixtures/*.json  fixtures/fixtures.h（產生的）
```

## 檢查點（需要使用者）

CYD 沒有接在開發電腦上，所以實機驗證分成四個檢查點（CP），交給使用者做。
- 每個檢查點要給使用者：要燒錄的指令、要確認的項目，以及要貼回來的序列輸出。
- 發出檢查點請求後，**繼續做下一個只需要電腦的 task**，不用等回覆。
- Task 7 需要 CP2 錄好的測試資料。等 CP2 的時候，先做 Task 8 到 11。
- 必須等 CP1 通過才能開始 Task 12。
- 必須等 CP2 的 `--verify` 全部通過（或差異已處理）才能開始 Task 13。

---

### Task 1：專案骨架與工具鏈

**Files:**
- Create: `platformio.ini`、`partitions.csv`、`include/lv_conf.h`、`include/app_config.h`、`include/secrets.h.example`、`src/main.cpp`、`tools/test.ps1`、`test/test_sanity/test_main.cpp`
- Modify: `.gitignore`（加上 `include/secrets.h`、`.downloads/`）

**Interfaces:**
- Produces: 三個環境；在電腦上跑 `pwsh tools/test.ps1` 會跑完全部 native 測試。`app_config.h` 是所有常數的唯一來源，各 task 往裡面加。

- [ ] **Step 1：寫 `platformio.ini`**
  - `[env]` 共用設定：
    - `platform = https://github.com/pioarduino/platform-espressif32/releases/download/stable/platform-espressif32.zip`
    - `framework = arduino`、`board = esp32dev`、`board_build.partitions = partitions.csv`、`monitor_speed = 115200`
    - `lib_deps = lvgl/lvgl@^9, lovyan03/LovyanGFX@^1, bblanchon/ArduinoJson@^7`
    - `build_flags = -DLV_CONF_INCLUDE_SIMPLE -Iinclude -Iassets`
  - `[env:cyd2usb]`：`-DCYD_PANEL_ST7789=1 -DCYD_INVERT=1`
  - `[env:cyd]`：`-DCYD_PANEL_ILI9341=1 -DCYD_INVERT=0`
  - `[env:native]`：
    - `platform = native`、`test_framework = unity`、`lib_deps = bblanchon/ArduinoJson@^7`
    - `build_flags = -std=gnu++17 -DNATIVE_TEST`
    - `build_src_filter = -<*>`（native 只編譯 `lib/` 和測試）

  第一次安裝完成後，把 platform 實際解析到的版本號寫回 `platformio.ini` 鎖定。
- [ ] **Step 2：`partitions.csv`**
  - nvs：0x9000，大小 0x6000
  - phy_init：0xF000，大小 0x1000
  - factory app：0x10000，大小 0x3F0000

  確認最後一個分割區的結尾不超過 0x400000。
- [ ] **Step 3：`include/lv_conf.h`**
  - `LV_COLOR_DEPTH 16`
  - `LV_USE_STDLIB_MALLOC LV_STDLIB_CLIB`、`LV_USE_STDLIB_STRING LV_STDLIB_CLIB`
  - `LV_USE_QRCODE 1`、`LV_FONT_FMT_TXT_LARGE 1`、`LV_USE_FONT_COMPRESSED 1`
  - 只開 `LV_FONT_MONTSERRAT_14 1` 當暫時的預設字型，Task 11 完成後會關掉；其他 `LV_FONT_MONTSERRAT_*` 都設 0
  - `LV_USE_FONT_PLACEHOLDER 1`：缺字時畫出 □
  - `LV_USE_LOG 1`、`LV_LOG_LEVEL LV_LOG_LEVEL_WARN`、`LV_LOG_PRINTF 1`
  - `LV_DEF_REFR_PERIOD 20`
- [ ] **Step 4：`tools/test.ps1`**

  把 `C:\msys64\ucrt64\bin` 加到 PATH 最前面，然後執行 `& "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe" test -e native @args`。傳回 pio 的 exit code。
- [ ] **Step 5：`test/test_sanity/test_main.cpp`**

  寫一個 `TEST_ASSERT_EQUAL(2, 1 + 1)`。

  執行 `pwsh tools/test.ps1 -f test_sanity`，預期看到 `1 Tests 0 Failures`。
- [ ] **Step 6：`src/main.cpp`**

  `setup()` 只印出 `"boot ok, free heap=%u"`，`loop()` 是空的。

  執行 `pio run -e cyd2usb` 和 `pio run -e cyd`，預期兩個都 `SUCCESS`。
- [ ] **Step 7：Commit**

  `git commit -m "chore: PlatformIO skeleton with cyd2usb/cyd/native envs"`

### Task 2：螢幕、觸控、LVGL 和觸控校正

**Files:**
- Create: `src/hw/display.h/.cpp`、`src/hw/touch_calib.h/.cpp`、`src/sys/storage.h/.cpp`
- Modify: `src/main.cpp`

**Interfaces:**
- Produces：
  - `display.h`：
    - `void display_init();`：建立 LGFX 和 LVGL display/indev，橫向，單塊 320×20 的 DMA 繪圖緩衝。
    - `void display_set_brightness(uint8_t percent);`
    - `void display_tick();`：在 `loop()` 裡呼叫 `lv_timer_handler`。
    - `bool display_touch_raw(uint16_t& x, uint16_t& y);`
  - `touch_calib.h`：
    - `bool touch_calib_run();`：阻塞式四角校正，結果存進 NVS。
    - `bool touch_calib_load();`
  - `storage.h`：
    - `namespace storage`，包含 `getString/putString/getU32/putU32/getBlob/putBlob/remove/clearAuth()`。
    - Preferences 的 namespace 是 `"cyd"`。
    - key 有：`wifi_ssid`、`wifi_pass`、`client_id`、`refresh_tok`、`auth_at`、`touch_cal`、`brightness`。

- [ ] **Step 1**：寫 LovyanGFX 設定。
  - `CYD_PANEL_ST7789` 用 `Panel_ST7789`，`CYD_PANEL_ILI9341` 用 `Panel_ILI9341`；`invert = CYD_INVERT`。
  - 螢幕 SPI 用 HSPI，頻率 40 MHz。
  - 觸控用 `Touch_XPT2046`，獨立 SPI（VSPI）並設 `bus_shared=false`，頻率 2.5 MHz。
  - 背光 GPIO 21 用 LEDC PWM。
- [ ] **Step 2**：LVGL 接合。
  - flush 用 `pushImageDMA`。如果 LVGL 和 LGFX 的位元組順序不同，就在 flush 裡交換。
  - indev 讀取已校正的座標。
  - tick 用 `lv_tick_set_cb(millis)`。
- [ ] **Step 3**：寫 `touch_calib_run()`。
  - 依序在四個角畫十字，讀 raw 值，算出 `lgfx::touch` 的校正參數，存進 `touch_cal`。
  - `main.cpp` 開機時如果 `touch_calib_load()` 回傳 false，就先跑校正。
- [ ] **Step 4**：在 `main.cpp` 加一個測試畫面。
  - 上半部是紅、綠、藍、白、黑五個色塊，每塊下方標上顏色名稱。左上角寫一行英文 `TOP-LEFT`。
  - 觸碰時在觸碰點畫一個小圓。
  - 序列埠每 2 秒印一次 `heap free=%u min=%u`。
- [ ] **Step 5**：`pio run -e cyd2usb` 和 `pio run -e cyd` 都要成功。
- [ ] **Step 6**：Commit `feat: display, touch calibration and LVGL bring-up`

### Task 3：網路、TLS 和封面解碼的 heap 原型 → 發出 CP1

**Files:**
- Create: `src/sys/https.h/.cpp`、`src/app/images.h/.cpp`
- Modify: `src/main.cpp`（開發用原型，Task 15 會換掉）

**Interfaces:**
- Produces：
  - `https.h`：
    - `class Https`
      - `bool begin(const char* host);`
      - `int request(const char* method, const char* path, const char* bearer, const char* contentType, const char* body, ResponseSink& sink);`
      - `void close();`
      - `bool reused() const;`
    - `struct ResponseSink { virtual void onHeader(const char* name, const char* value) {} virtual Stream& body() = 0; }`，用來把 body 交給 ArduinoJson 或 JPEG 解碼器串流處理。
    - 同一時間只能有一條連線：換 host 會先 `close()`。
    - 對同一個 host 維持 HTTP/1.1 keep-alive。
    - 根 CA 只放 `api.spotify.com`、`accounts.spotify.com`、`i.scdn.co` 需要的那幾張。用 `openssl s_client -showcerts` 確認後，以 PEM 常數寫進 `https.cpp`。
  - `images.h`：
    - `bool images_init();`：開機時配置 132×132 RGB565 的封面緩衝（約 35 KB）。
    - `bool images_load_cover(Https&, const char* url);`：300 px 的 JPEG 以 1/2 比例解碼，再置中裁成 132 px。
    - `const lv_image_dsc_t* images_cover();`
    - `bool images_load_thumb(Https&, const char* url, uint8_t slot);`：64 px 的 JPEG 以 1/2 比例解碼成 32 px，再裁成 30 px。
    - `const lv_image_dsc_t* images_thumb(uint8_t slot);`
    - `constexpr uint8_t kThumbSlots = 10;`
    - 解碼用 LovyanGFX 內建的 JPEG（`drawJpg` 加上 `DataWrapper`，從 HTTP body 串流讀取），畫進以固定緩衝為底的 `LGFX_Sprite`。

- [ ] **Step 1**：實作 `Https`。
  - 以 `WiFiClientSecure` 為基礎，自己寫 HTTP/1.1 請求。
  - 解析 status 和 header，支援 `Content-Length` 和 `chunked`。
  - body 在讀完之前不能再發下一個請求。
- [ ] **Step 2**：WiFi 和 SNTP。
  - `main.cpp` 原型讀 `include/secrets.h` 裡的 `WIFI_SSID` 和 `WIFI_PASS`。使用者自己複製 `secrets.h.example` 再填入，開發者不碰密碼。
  - 用 `configTzTime("CST-8", "pool.ntp.org", "time.google.com")` 對時。
- [ ] **Step 3**：原型流程。
  1. `GET https://api.spotify.com/v1/me` 不帶 token，預期 `401`，印出 `api 401 ok`。
  2. 下載一張公開的 300 px 封面：網址在 `app_config.h` 裡的 `DEV_COVER_URL`，從 Task 6 錄到的資料裡挑一張填入；Task 6 還沒完成時，先用 `https://i.scdn.co/image/` 開頭的任何公開圖片。
  3. 用 `lv_image` 顯示在 (10,10)。
  4. 每一步之後都印出 `heap free/min` 和 `largest_free_block`。
- [ ] **Step 4**：`pio run -e cyd2usb` 要成功，記下大小報告。
- [ ] **Step 5**：Commit `feat: TLS client, cover decode and heap spike`
- [ ] **Step 6：發出 CP1**。

  給使用者：
  - 複製 `include/secrets.h.example` 成 `include/secrets.h`，填入 WiFi 資料。
  - 用 `pio run -e cyd2usb -t upload` 燒錄，再用 `pio device monitor` 看序列輸出。
  - 回報以下內容：
    - 五個色塊的顏色和名稱是否對得上
    - 文字方向是否正確
    - 觸碰點是否準確
    - 封面是否正常顯示（顏色沒有反、沒有錯位）
    - 序列輸出完整內容（特別是 `heap min` 和 `largest_free_block`）

  **通過標準**：顏色和方向都正確，而且 heap min ≥ 30 KB。
  - 顏色或方向不對：調整 `CYD_INVERT`、RGB order 或 rotation，再請使用者重測。
  - heap 不夠：照 spec 3.4 的刪減順序處理。看不出差別的調整（縮小 mbedTLS 輸出緩衝、減少 WiFi 接收緩衝）要用 pioarduino 的 `custom_sdkconfig` 設定，例如 `CONFIG_MBEDTLS_ASYMMETRIC_CONTENT_LEN=y`、`CONFIG_MBEDTLS_SSL_OUT_CONTENT_LEN=4096`、`CONFIG_ESP_WIFI_DYNAMIC_RX_BUFFER_NUM=16`。

### Task 4：PKCE、URL 工具和回呼網址解析

**Files:**
- Create: `lib/core/src/pkce.h/.cpp`、`lib/core/src/callback_url.h/.cpp`
- Test: `test/test_pkce/test_main.cpp`、`test/test_callback_url/test_main.cpp`

**Interfaces:**
- Produces（全部在 `namespace sp`）：
  - `void sha256(const uint8_t* data, size_t len, uint8_t out[32]);`：可攜的純 C++ 實作。
  - `std::string base64url(const uint8_t* data, size_t len);`：不補 `=`。
  - `std::string urlEncode(const std::string&);`、`std::string urlDecode(const std::string&);`
  - `std::string makeCodeVerifier(const uint8_t random32[32]);`：回傳 43 個字元。
  - `std::string codeChallengeS256(const std::string& verifier);`
  - `std::string buildAuthorizeUrl(const std::string& clientId, const std::string& challenge, const std::string& state);`：redirect URI 和 scopes 取自 `app_config.h`（native 測試時另外定義同樣的值）。
  - `std::string buildTokenExchangeBody(const std::string& clientId, const std::string& code, const std::string& verifier);`
  - `std::string buildRefreshBody(const std::string& clientId, const std::string& refreshToken);`
  - `bool isValidClientId(const std::string&);`：必須剛好 32 個十六進位字元（大小寫都可以）。
  - `struct CallbackResult { enum Status { Ok, MissingCode, StateMismatch, AuthError, Malformed } status; std::string code; std::string error; };`
  - `CallbackResult parseCallback(const std::string& pasted, const std::string& expectedState);`

- [ ] **Step 1：寫失敗的測試**
  - `test_sha256_abc`：`sha256("abc")` 的 hex 是 `ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad`。
  - `test_rfc7636_vector`：`codeChallengeS256("dBjftJeZ4CVP-mB92K27uhbUJU1p1r7wW1gFWFOEjXk")` 等於 `"E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM"`。
  - `test_verifier_length`：`makeCodeVerifier(32 個 0x00)` 長度是 43，而且只包含 `[A-Za-z0-9_-]`。
  - `test_authorize_url`：網址必須包含以下片段：
    - `https://accounts.spotify.com/authorize?`
    - `client_id=0123456789abcdef0123456789abcdef`
    - `response_type=code`
    - `redirect_uri=http%3A%2F%2F127.0.0.1%3A8989%2Flogin`
    - `code_challenge_method=S256`
    - `scope=user-read-playback-state%20user-modify-playback-state`
  - `test_token_bodies`：exchange body 等於 `client_id=…&grant_type=authorization_code&code=…&redirect_uri=http%3A%2F%2F127.0.0.1%3A8989%2Flogin&code_verifier=…`；refresh body 等於 `client_id=…&grant_type=refresh_token&refresh_token=…`。
  - `test_client_id`：32 個 hex 字元回傳 true；31 個字元、含 `g`、前後有空白，都回傳 false。
  - 回呼解析：
    - `test_callback_full_url`：`http://127.0.0.1:8989/login?code=AQB1&state=s1` 加上 expected `s1`，結果是 `Ok`，code 是 `AQB1`。
    - `test_callback_query_only`：`?code=AQB1&state=s1` 和 `code=AQB1&state=s1` 都是 `Ok`。
    - `test_callback_whitespace`：前後有空白和換行，結果仍是 `Ok`。
    - `test_callback_encoded`：`code=AQ%2DB&state=s1` 解出的 code 是 `AQ-B`。
    - `test_callback_state_mismatch`：state 是 `s2`，結果是 `StateMismatch`。
    - `test_callback_error`：`?error=access_denied&state=s1` 的結果是 `AuthError`，error 是 `access_denied`。
    - `test_callback_missing_code`：`?state=s1` 的結果是 `MissingCode`。
    - `test_callback_garbage`：`hello` 的結果是 `Malformed`。
- [ ] **Step 2**：執行 `pwsh tools/test.ps1 -f test_pkce -f test_callback_url`，預期編譯失敗或測試 FAIL。
- [ ] **Step 3**：實作上面列出的所有函式。
- [ ] **Step 4**：再跑一次同樣的指令，預期全部 PASS。
- [ ] **Step 5**：Commit `feat(core): PKCE and OAuth callback parsing`

### Task 5：Token 規則、重試規則、時間規則和播放時鐘

**Files:**
- Create: `lib/core/src/token_state.h/.cpp`、`lib/core/src/retry_policy.h/.cpp`、`lib/core/src/timing_policy.h/.cpp`、`lib/core/src/playback_clock.h/.cpp`
- Test: `test/test_token_state/`、`test/test_retry_policy/`、`test/test_timing_policy/`、`test/test_playback_clock/`

**Interfaces:**
- Consumes：`sp::TokenResponse`（在 Task 7 的 `models.h` 定義；本 task 先在 `models.h` 建立這個 struct，Task 7 再往裡面補其他型別）。

  `struct TokenResponse { std::string accessToken; std::string refreshToken; uint32_t expiresIn; std::string error; };`

  `refreshToken` 是空字串代表回應裡沒有附；`error` 放 OAuth 的錯誤代碼。
- Produces：
  - Token：
    - `struct TokenState { std::string accessToken, refreshToken; int64_t accessExpiresAt = 0; int64_t authorizedAt = 0; };`
    - `bool needsRefresh(const TokenState&, int64_t now);`：`now >= accessExpiresAt - 90` 時回傳 true。
    - `enum class TokenApply { Ok, NeedsRelogin, TransientError };`
    - `TokenApply applyTokenResponse(TokenState&, int httpStatus, const TokenResponse&, int64_t now, bool isInitialExchange);`
    - `int64_t loginExpiresAt(const TokenState&);`：等於 `authorizedAt + 180*86400`。
    - `bool loginExpiryWarning(const TokenState&, int64_t now);`：`now >= loginExpiresAt - 14*86400` 時回傳 true。
    - `std::string formatDateTaipei(int64_t epoch);`：輸出 `YYYY-MM-DD`，固定 UTC+8。
  - 錯誤與重試：
    - `enum class ErrorKind { None, NoActiveDevice, PremiumRequired, RateLimited, QuotaExceeded, Unauthorized, NotFound, Forbidden, Server, Network, NeedsRelogin, Other };`
    - `struct HttpOutcome { int status; int retryAfterS = -1; std::string reason; bool isGet; bool reusedConnection; uint8_t attempt; bool alreadyRefreshed; };`
    - `struct RetryDecision { enum Action { Done, RefreshThenRetry, Retry, Fail } action; uint32_t delayMs; ErrorKind kind; };`
    - `RetryDecision decide(const HttpOutcome&);`
    - `std::string errorToast(ErrorKind, uint32_t delayMs);`：回傳 Global Constraints 裡的文案；不需要提示時回傳空字串。
  - 省電與輪詢：
    - `enum class ScreenPower { On, Dimmed, Off };`
    - `ScreenPower screenPowerFor(uint32_t idleMs, bool isPlaying);`
    - `uint32_t pollIntervalMs(ScreenPower, bool isPlaying);`
  - 播放時鐘：
    - `class PlaybackClock { public: void sync(uint32_t progressMs, uint32_t durationMs, bool playing, uint32_t nowMs); void setPlaying(bool, uint32_t nowMs); void seekLocal(uint32_t ms, uint32_t nowMs); uint32_t positionAt(uint32_t nowMs) const; };`：位置不能超過歌曲長度。
  - 重複模式（放在 `models.h`）：
    - `enum class RepeatMode : uint8_t { Off, Context, Track };`
    - `RepeatMode nextRepeat(RepeatMode);`
    - `const char* repeatParam(RepeatMode);`

- [ ] **Step 1：寫失敗的測試**
  - Token：
    - `test_needs_refresh_margin`：expiresAt 是 1000；now 為 909 時是 false，910 時是 true。
    - `test_rotation_replaces`：refreshToken 是 "new" 時，state.refreshToken 變成 "new"。
    - `test_rotation_absent_keeps`：refreshToken 是空字串時，保留 "old"。
    - `test_expires_at`：expiresIn 是 3600、now 是 100 時，accessExpiresAt 是 3700。
    - `test_initial_sets_authorized_at`：第一次交換時 authorizedAt 等於 now；之後的 refresh 不會改變它。
    - `test_invalid_grant`：status 400 且 error 是 `invalid_grant`，回傳 `NeedsRelogin`。
    - `test_token_5xx`：status 503，回傳 `TransientError`，state 不變。
    - `test_login_expiry`：authorizedAt 是 0 時，`loginExpiresAt` 等於 15552000；now 為 14342399 時沒有警告，14342400 時有警告。
    - `test_format_date`：`formatDateTaipei(1797638400)` 等於 `"2026-12-19"`（台北時間 2026-12-19 08:00）。
  - 重試：
    - `test_2xx_done`：200、204 都是 `Done`。
    - `test_401_refresh_once`：401 且還沒更新過 token，動作是 `RefreshThenRetry`；已經更新過，就是 `Fail` 加 `Unauthorized`。
    - `test_429_retry_after`：429、retryAfterS 是 5、attempt 是 0，動作是 `Retry`，delayMs 是 5000。
    - `test_429_cap`：retryAfterS 是 120 時，delayMs 是 30000。
    - `test_429_default`：沒有 `Retry-After` 時，delayMs 是 1000。
    - `test_429_give_up`：attempt 是 3 時，動作是 `Fail` 加 `RateLimited`。
    - `test_quota`：429、reason 是 `QUOTA_EXCEEDED`、retryAfterS 是 120，動作是 `Fail` 加 `QuotaExceeded`，delayMs 是 120000（不受 30 秒上限）。
    - `test_5xx_get_once`：503、GET、attempt 0，動作是 `Retry`，delayMs 是 800；attempt 1 時是 `Fail` 加 `Server`；PUT 在 attempt 0 就直接 `Fail`。
    - `test_no_active_device`：404 且 reason 是 `NO_ACTIVE_DEVICE`，結果是 `Fail` 加 `NoActiveDevice`。
    - `test_premium`：403 且 reason 是 `PREMIUM_REQUIRED`，結果是 `PremiumRequired`；其他 403 是 `Forbidden`。
    - `test_stale_keepalive`：status 0、reusedConnection 為 true、attempt 0，動作是 `Retry`，delayMs 是 0；連線不是重複使用的，就是 `Fail` 加 `Network`。
    - `test_toasts`：
      - `errorToast(NoActiveDevice, 0)` 等於「沒有播放中的裝置」
      - `errorToast(PremiumRequired, 0)` 等於「這個操作需要 Premium」
      - `errorToast(RateLimited, 5000)` 和 `errorToast(QuotaExceeded, 5000)` 都等於「Spotify 忙碌中，5 秒後再試」
  - 省電與輪詢：
    - `test_power`：播放中、閒置 999999 ms，結果是 On。暫停時：閒置 179999 是 On、180000 是 Dimmed、599999 是 Dimmed、600000 是 Off。
    - `test_poll`：On 且播放中是 3000、On 且暫停是 5000、Dimmed 是 15000、Off 是 60000。
  - 播放時鐘：
    - `test_clock_advances`：在時間 1000 同步 sync(10000, 200000, true)，在 4000 時的位置是 13000。
    - `test_clock_paused`：暫停時位置不動。
    - `test_clock_clamps`：位置不會超過歌曲長度。
    - `test_seek_local`：seekLocal 之後的位置正確。
  - 重複模式：
    - `test_repeat_cycle`：順序是 Off → Context → Track → Off；對應的參數依序是 `off`、`context`、`track`。
- [ ] **Step 2**：執行 `pwsh tools/test.ps1 -f test_token_state -f test_retry_policy -f test_timing_policy -f test_playback_clock`，預期 FAIL。
- [ ] **Step 3**：實作。
- [ ] **Step 4**：再跑一次，預期全部 PASS。
- [ ] **Step 5**：Commit `feat(core): token, retry, power/poll policies and playback clock`

### Task 6：電腦端登入工具、錄製真實回應、驗證 API 規則 → 發出 CP2

**Files:**
- Create: `tools/spotify_login.py`、`tools/record_fixtures.py`、`test/fixtures/README.md`
- Modify: `.gitignore`（`.secrets/` 已經在裡面）、`README.md`（新增「建立 Spotify App」一節）

**Interfaces:**
- Produces：
  - `test/fixtures/*.json`：已清除個資的真實回應，檔名照下面固定。
  - `test/fixtures/fixtures.h`：自動產生，每個 JSON 對應一個 `static const char FX_<NAME>[] = R"FX( … )FX";`。
  - 固定檔名：`player_playing.json`、`player_episode.json`（使用者剛好在播 Podcast 才錄得到；沒有就手寫）、`devices.json`、`me_playlists.json`、`playlist.json`、`playlist_items.json`、`saved_tracks.json`、`recently_played.json`、`album.json`、`album_tracks.json`、`artist.json`、`artist_albums.json`、`search.json`、`library_contains.json`、`token_refresh.json`（token 用假值）、`error_no_active_device.json`、`error_quota.json`（手寫）、`editorial_playlist_items_404.json`。

- [ ] **Step 1：寫 `tools/spotify_login.py`**（只用 stdlib）。
  - 從 `.secrets/client_id.txt` 讀取 Client ID。
  - 產生 verifier、challenge 和 state，用 `webbrowser.open` 打開 authorize 網址。
  - 用 `http.server` 在 `127.0.0.1:8989` 處理 `/login`：比對 state，交換 token，寫進 `.secrets/spotify_token.json`（欄位：`client_id`、`access_token`、`refresh_token`、`expires_at`、`authorized_at`）。最後回應一個「已登入，可以關掉這頁」的 HTML。
  - 有 `--refresh` 參數時只做 refresh，並套用 token 輪替規則。
- [ ] **Step 2：寫 `tools/record_fixtures.py`**。
  - 依序呼叫 spec 6.2 裡所有 GET 端點，參數照 spec。播放清單相關的 ID 取自 `/me/playlists` 的第一個；歌手、專輯取自目前播放的歌，沒有在播就取自搜尋「周杰倫」的結果。
  - 清除個資：把 `user.id`、`display_name`、`owner.id`、`owner.display_name`、`external_urls.spotify` 裡的使用者網址換成 `user123`、`使用者`；使用者私人歌單的名稱換成 `我的歌單 N`。曲目、歌手、專輯名稱都保留。
  - 加上 `--verify` 時：逐一印出每個端點的實際 status，對照 spec 3.2 的預期，標出 PASS 或 MISMATCH。編輯精選歌單（ID 以 `37i9` 開頭）讀曲目預期 404。
  - 加上 `--control` 時：會實際控制播放，依序做 `pause`、`play`、`next`、`previous`、`volume`、`shuffle`、`repeat`、`queue`，並記錄 status。**執行前要在畫面上提示使用者並等他按 Enter**；沒有加這個參數就不碰播放。
  - 最後產生 `fixtures.h`。
- [ ] **Step 3**：在 `README.md` 加上建立 Spotify App 的步驟。
  1. 打開 developer.spotify.com/dashboard，按 Create app。
  2. Redirect URI 填 `http://127.0.0.1:8989/login`。
  3. API 勾選 Web API。
  4. 把 Client ID 存到 `.secrets/client_id.txt`。
- [ ] **Step 4：發出 CP2**。

  請使用者：
  - 建好 App，把 Client ID 放進 `.secrets/client_id.txt`。
  - 在手機上打開 Spotify 並播放一首歌。
  - 讓開發者執行 `python tools/spotify_login.py`，使用者在跳出的瀏覽器裡自己登入。
  - 開發者再執行 `python tools/record_fixtures.py --verify`，以及在使用者同意下加上 `--control`。

  如果 `--verify` 有任何 MISMATCH，先把差異寫進 spec 3.2，再請使用者確認是否需要調整設計，之後才能繼續 Task 13。
- [ ] **Step 5**：確認提交的 fixtures 裡沒有 token 和使用者 ID。

  執行 `git grep -nE "BQ[A-Za-z0-9_-]{20}|AQ[A-Za-z0-9_-]{20}" test/fixtures`，預期沒有任何結果。

  Commit `test: recorded Spotify fixtures and login tooling`

### Task 7：Model 與 JSON 解析

**Files:**
- Create: `lib/core/src/models.h`（接續 Task 5）、`lib/core/src/utf8.h/.cpp`、`lib/core/src/parse.h/.cpp`
- Test: `test/test_parse/test_main.cpp`、`test/test_utf8/test_main.cpp`

**Interfaces:**
- Produces（`namespace sp`）：
  - 列舉：
    - `enum class ItemType : uint8_t { Track, Episode, Album, Artist, Playlist, Unknown };`
    - `enum class DeviceType : uint8_t { Smartphone, Computer, Speaker, TV, Other };`
  - 字串長度上限（bytes）：`kTitleMax = 160`、`kSubMax = 160`、`kUrlMax = 120`、`kIdMax = 64`。
  - 資料結構：
    - `struct Device { std::string id, name; DeviceType type; bool isActive, isRestricted, supportsVolume; int8_t volumePercent; };`：音量未知時是 -1。
    - `struct Playback { bool hasItem; bool isPlaying; ItemType type; std::string itemId, itemUri, title, subtitle, album, coverUrl300, contextUri; uint32_t progressMs, durationMs; bool shuffle; RepeatMode repeat; Device device; };`
      - 曲目：`subtitle` 是用「、」連接的歌手名稱。
      - Podcast：`subtitle` 是節目名稱。
    - `struct ListRow { ItemType type; std::string id, uri, title, subtitle, thumbUrl; uint32_t durationMs; };`
      - 曲目：subtitle 是「歌手 · 專輯」。
      - 歌單：subtitle 是「歌單 · N 首」；擁有者是 `spotify` 時改成「Spotify · 只能整個播放」。
      - 專輯：subtitle 是「專輯 · 歌手」。
      - 歌手：subtitle 是「歌手」。
    - `struct Page { std::vector<ListRow> rows; uint32_t total, offset; bool hasNext; };`
    - `struct SearchResults { Page tracks, artists, albums, playlists; };`
    - `struct DetailHeader { ItemType type; std::string id, uri, title, subtitle, coverUrl; uint32_t total; bool itemsReadable = true; };`
    - `struct ApiErrorBody { int status; std::string reason, message; };`
  - 分頁的種類：`enum class PageKind : uint8_t { MyPlaylists, PlaylistItems, SavedTracks, RecentlyPlayed, AlbumTracks, ArtistAlbums, SearchTracks, SearchArtists, SearchAlbums, SearchPlaylists };`
  - 解析函式（filter 和 fromJson 成對使用）：
    - `JsonDocument playbackFilter();` / `void fromJson(JsonVariantConst, Playback&);`
    - `JsonDocument devicesFilter();` / `void fromJson(JsonVariantConst, std::vector<Device>&);`
    - `JsonDocument pageFilter(PageKind);` / `void fromJson(JsonVariantConst, PageKind, Page&);`
    - `JsonDocument searchFilter();` / `void fromJson(JsonVariantConst, SearchResults&);`
    - `JsonDocument detailFilter(ItemType);` / `void fromJson(JsonVariantConst, ItemType, DetailHeader&);`
    - `void fromJson(JsonVariantConst, TokenResponse&);`：要同時處理 token 端點的 `{"error":"invalid_grant"}`（字串）格式。
    - `void fromJson(JsonVariantConst, ApiErrorBody&);`：處理 Web API 的 `{"error":{"status","message","reason"}}` 格式。
    - `bool containsFromJson(JsonVariantConst);`
    - device 端直接從 stream 解析：`deserializeJson(doc, stream, DeserializationOption::Filter(f))`。
    - 測試端從字串解析。
  - 封面網址：`coverUrl300` 挑寬度最接近 300 的那張；`thumbUrl` 挑最小的那張。
  - 字串處理：
    - `void truncate_utf8(std::string&, size_t maxBytes);`：只能在字元邊界截斷，截掉時補上 `…`，總長度不超過 maxBytes。
    - `bool utf8_next(const char*& p, uint32_t& cp);`

- [ ] **Step 1：寫失敗的測試**（用 `fixtures.h`）
  - `test_playback_track`：hasItem 為 true，title、subtitle 和 fixture 相同；`device.name` 不是空字串；`coverUrl300` 以 `https://i.scdn.co/image/` 開頭；repeat 和 shuffle 正確對應。
  - `test_playback_episode`：type 是 Episode，subtitle 是節目名稱。
  - `test_playback_empty`：空字串輸入（代表 204）時，hasItem 為 false。
  - `test_playback_null_fields`：手寫一份 `item: null`、`device.volume_percent: null` 的 JSON，結果是 hasItem 為 false、volumePercent 為 -1，而且不當機。
  - `test_devices`：數量和 fixture 一致；`type: "Smartphone"` 對應到 Smartphone；不認得的類型對應到 Other。
  - `test_page_playlists`：rows 數量、total、hasNext（看 `next` 是否為 null）都正確；擁有者是 spotify 的歌單 subtitle 是「Spotify · 只能整個播放」。
  - `test_page_playlist_items`：曲目列的 subtitle 是「歌手 · 專輯」。
  - `test_page_saved_and_recent`、`test_page_album_tracks`（專輯曲目沒有附圖，所以 thumbUrl 是空字串）、`test_page_artist_albums`。
  - `test_search`：四類都有資料，每類最多 10 筆。
  - `test_detail_playlist`：`playlist.json` 解出的 title、total 正確，`itemsReadable` 為 true。（讀曲目回 404 時，由 `Api::playlistItems` 的呼叫端把它設成 false，不在這裡測。）
  - `test_token`：`token_refresh.json` 的 expiresIn 是 3600；手寫 `{"error":"invalid_grant"}`，解出的 error 是 `invalid_grant`。
  - `test_error_reason`：`error_no_active_device.json` 的 reason 是 `NO_ACTIVE_DEVICE`；`error_quota.json` 的 reason 是 `QUOTA_EXCEEDED`。
  - `test_contains`：`[true]` 解出 true。
  - `test_truncate_utf8`：
    - 「晴天晴天」每個字 3 bytes；`maxBytes=10` 的結果是「晴天…」（6+3=9 bytes），而且是合法的 UTF-8。
    - 只有拉丁字母時，截斷結果正確。
    - 字串含有 4 bytes 的 emoji（U+1F3B5）時，不會切在 emoji 中間。
  - `test_long_title_capped`：手寫 500 bytes 的 CJK 歌名，`fromJson` 之後長度 ≤ 160，而且是合法的 UTF-8。
- [ ] **Step 2**：執行 `pwsh tools/test.ps1 -f test_parse -f test_utf8`，預期 FAIL。
- [ ] **Step 3**：實作。filter 只保留結構裡用得到的欄位，`images` 只留 `url` 和 `width`。
- [ ] **Step 4**：再跑一次，預期 PASS。
- [ ] **Step 5**：Commit `feat(core): models and filtered JSON parsing`

### Task 8：字集、注音字典產生器和字典讀取器

**Files:**
- Create: `tools/charset.py`、`tools/build_dict.py`、`lib/zhuyin/src/syllable.h`（只放音節編碼）、`lib/zhuyin/src/dict.h/.cpp`、`assets/charset.txt`、`assets/dict/zhuyin_dict.c`、`assets/LICENSES.md`
- Test: `test/test_zhuyin_dict/test_main.cpp`、`test/fixtures/mini_dict.tsv`、`test/fixtures/mini_dict.h`（產生的）

**Interfaces:**
- Produces（`namespace zy`）：
  - 音節編碼：`uint16_t packSyllable(uint8_t initial, uint8_t medial, uint8_t final_, uint8_t tone);`
    - initial 0–21：0 代表沒有，1–21 依序是 ㄅㄆㄇㄈㄉㄊㄋㄌㄍㄎㄏㄐㄑㄒㄓㄔㄕㄖㄗㄘㄙ
    - medial 0–3：ㄧㄨㄩ
    - final 0–13：ㄚㄛㄜㄝㄞㄟㄠㄡㄢㄣㄤㄥㄦ
    - tone 1–5：一聲、ˊ、ˇ、ˋ、˙
    - 位元排列：`initial<<9 | medial<<7 | final<<3 | tone`
  - `bool parseZhuyin(const std::string& utf8, uint16_t& code);`：例如 `ㄐㄧㄝˊ`，沒有聲調符號的視為一聲。
  - 字典讀取：

    ```cpp
    class Dict {
     public:
      bool load(const uint8_t* blob, size_t len);
      size_t charsFor(uint16_t syl, std::vector<std::string>& out, size_t max) const;
      size_t phrasesExact(const uint16_t* syls, size_t n, std::vector<std::string>& out, size_t max) const;
      size_t associations(const std::string& firstChar, std::vector<std::string>& out, size_t max) const;
    };
    ```
    - 三個查詢函式的結果都依頻率由高到低排列。
    - `associations` 回傳的是去掉第一個字之後剩下的部分。
  - `extern const uint8_t zhuyin_dict_blob[]; extern const size_t zhuyin_dict_blob_len;`：放在 `assets/dict/zhuyin_dict.c`，宣告成 `const`，所以會放在 flash。
  - 中間格式 TSV，每行是 `詞<TAB>注音音節（用空白分隔）<TAB>頻率整數`。單字也算長度 1 的詞。
- 二進位格式（`ZYD1`）由實作者自己設計，但必須滿足：
  - 前三種查詢都能用二分搜尋或索引完成，不需要把資料複製到 RAM。
  - 檔案總大小 ≤ 512 KB。
  - 格式說明寫在 `dict.h` 的註解裡。

- [ ] **Step 1**：下載 McBopomofo 到 `.downloads/mcbopomofo/`。
  - 先確認資料檔的授權，結論寫進 `assets/LICENSES.md`。只能用 MIT 或 BSD 這類寬鬆授權；如果資料是 LGPL，就停下來回報使用者，不要使用。
  - 找出讀音加頻率的資料檔，在 `build_dict.py` 寫一個轉換器，輸出中間格式 TSV。
- [ ] **Step 2：`tools/charset.py`**，輸出 `assets/charset.txt`，每行一個字。收錄範圍：
  - ASCII 0x20–0x7E、Latin-1 0xA0–0xFF、Latin Extended-A 0x100–0x17F
  - 一般標點 0x2000–0x206F、CJK 符號 0x3000–0x303F、注音 0x3100–0x312F
  - 聲調符號 U+02C7、U+02CA、U+02CB、U+02D9
  - 全形符號 0xFF00–0xFFEF、假名 0x3040–0x30FF
  - cp950（Big5）可以解碼的所有字
  - GB2312 可以解碼的所有字
  - Shift_JIS 的第 16–47 區（JIS 第一水準漢字）
  - EUC-KR 0xB0A1–0xC8FE 範圍內的韓文

  用 `python -I tools/charset.py` 執行，最後印出總字數。
- [ ] **Step 3：`tools/build_dict.py`**
  - 讀中間格式 TSV。字典裡只能放 `charset.txt` 有的字，含有其他字的詞直接丟掉。
  - 單字全部收錄。詞依頻率取前 50,000 個，長度 2 到 4 字。
  - 輸出 `assets/dict/zhuyin_dict.c`。
  - 加上 `--tsv test/fixtures/mini_dict.tsv --header test/fixtures/mini_dict.h` 時，改輸出測試用的小字典，符號名稱是 `mini_dict_blob` 和 `mini_dict_blob_len`。
- [ ] **Step 4**：寫 `test/fixtures/mini_dict.tsv`，內容如下（頻率照寫）：

  ```
  周	ㄓㄡ	500
  州	ㄓㄡ	300
  洲	ㄓㄡ	200
  結	ㄐㄧㄝˊ	400
  節	ㄐㄧㄝˊ	300
  傑	ㄐㄧㄝˊ	100
  輪	ㄌㄨㄣˊ	150
  倫	ㄌㄨㄣˊ	100
  末	ㄇㄛˋ	80
  周杰倫	ㄓㄡ ㄐㄧㄝˊ ㄌㄨㄣˊ	100
  周末	ㄓㄡ ㄇㄛˋ	300
  傑出	ㄐㄧㄝˊ ㄔㄨ	50
  ```

  注意：「杰」不在單字表裡，只出現在「周杰倫」這個詞中。這是刻意設計的，用來測試詞庫和單字表互相獨立。
- [ ] **Step 5：寫失敗的測試**
  - `test_parse_zhuyin`：`ㄓㄡ` 解出 tone 1；`ㄐㄧㄝˊ` 解出 tone 2；`ㄦ` 可以單獨成為一個音節；`abc` 回傳 false。
  - `test_chars_for`：`ㄓㄡ` 的結果依序是 周、州、洲；max 為 2 時只回傳 2 個。
  - `test_phrase_exact`：〔ㄓㄡ, ㄐㄧㄝˊ, ㄌㄨㄣˊ〕得到「周杰倫」；〔ㄓㄡ, ㄐㄧㄝˊ〕得到 0 筆。
  - `test_associations`：「周」的結果依序是「末」、「杰倫」；「洲」得到 0 筆。
  - `test_real_dict_loads`：載入真正的 `zhuyin_dict_blob` 成功；`ㄓㄡ` 的第一個候選字是「周」；大小 ≤ 524288 bytes。
- [ ] **Step 6**：執行 `pwsh tools/test.ps1 -f test_zhuyin_dict`，預期先 FAIL，實作後全部 PASS。
- [ ] **Step 7**：Commit `feat(zhuyin): charset, dictionary builder and reader`

### Task 9：注音組字（大千規則）

**Files:**
- Modify: `lib/zhuyin/src/syllable.h/.cpp`
- Test: `test/test_zhuyin_syllable/test_main.cpp`

**Interfaces:**
- Produces：
  ```cpp
  class Composer {
   public:
    // symbol 是注音符號或聲調符號 ˊˇˋ˙ 的 code point。音節完成時回傳 true，可以用 take() 取走。
    bool press(char32_t symbol);
    bool pressSpace();              // 一聲；目前沒有任何符號時回傳 false
    bool backspace();               // 刪掉最後放進去的符號；本來就是空的時回傳 false
    bool empty() const;
    std::string display() const;    // 例如 "ㄐㄧㄝ"
    uint16_t take();                // 取走完成的音節編碼，並清空
    void clear();
  };
  ```

- [ ] **Step 1：寫失敗的測試**
  - `test_compose_tone1`：ㄓ、ㄡ、空白鍵，`pressSpace` 回傳 true，`take()` 等於 `packSyllable(ㄓ, 0, ㄡ, 1)`。
  - `test_compose_tone2`：ㄐ、ㄧ、ㄝ、ˊ，在按 ˊ 那一下回傳 true。
  - `test_replace_same_slot`：按 ㄓ 再按 ㄗ，display 是「ㄗ」。
  - `test_order_free`：先按 ㄡ 再按 ㄓ，display 仍是「ㄓㄡ」，因為顯示順序固定是聲母、介音、韻母。
  - `test_tone_without_symbol`：沒有任何符號時按 ˊ，回傳 false，什麼都不變。
  - `test_space_empty`：沒有任何符號時，`pressSpace()` 回傳 false。
  - `test_backspace`：按了 ㄐ、ㄧ 之後，退格一次 display 變成「ㄐ」；再退格一次變成空的；再退格回傳 false。
- [ ] **Step 2**：執行 `pwsh tools/test.ps1 -f test_zhuyin_syllable`，預期 FAIL。
- [ ] **Step 3**：實作。每個欄位記下自己是第幾個被按的，這樣退格時才知道要刪哪一個。
- [ ] **Step 4**：再跑一次，預期 PASS。
- [ ] **Step 5**：Commit `feat(zhuyin): Daqian syllable composer`

### Task 10：注音詞語輸入引擎

**Files:**
- Create: `lib/zhuyin/src/engine.h/.cpp`
- Test: `test/test_zhuyin_engine/test_main.cpp`（使用 `mini_dict.h`）

**Interfaces:**
- Consumes：Task 8 的 `Dict`、Task 9 的 `Composer`。
- Produces：
  ```cpp
  struct Candidate { std::string text; uint8_t consumes; bool association; };
  class Engine {
   public:
    explicit Engine(const Dict&);
    void pressSymbol(char32_t);
    void pressSpace();
    void backspace();
    void clearAll();
    void insertText(const std::string&);   // 英文和 123 鍵盤直接插入
    void setText(const std::string&);      // 回到鍵盤時，還原原本輸入的文字
    void choose(size_t index);
    const std::vector<Candidate>& candidates() const;
    std::string committed() const;         // 已經上屏的文字
    std::string pending() const;           // 待選緩衝區加上正在組的注音
    bool hasPending() const;
    static constexpr size_t kMaxBuffer = 8;
  };
  ```
- 候選列排序規則：設緩衝區有 n 個音節。
  1. n ≥ 2 時，先放跟整個緩衝區完全吻合的詞。
  2. 再依 k = n−1 到 2 的順序，放吻合前 k 個音節的詞。
  3. 最後放第一個音節的單字。
  4. 同樣的文字只出現一次，以第一次出現的位置為準。
- 空白鍵的規則：
  - 正在組字：補上一聲。
  - 沒有在組字但緩衝區有東西：等同 `choose(0)`。
  - 什麼都沒有：插入一個空白字元。
- 緩衝區已經有 8 個音節，又完成一個新音節時：先自動 `choose(0)`，再把新的音節加進去。
- 聯想：
  - 某次 `choose` 之後緩衝區變成空的，候選列就換成 `associations(剛上屏的最後一個字)`，並標記 `association=true`。
  - 選了聯想詞，就把它接在後面，然後以新的最後一個字再聯想一次。
  - 一按注音符號或退格，聯想就消失。
- 退格的順序：先刪正在組的注音，再刪緩衝區最後一個音節，最後刪已上屏文字的最後一個字。

- [ ] **Step 1：寫失敗的測試**
  - `test_phrase_first`：打出 ㄓㄡ、ㄐㄧㄝˊ、ㄌㄨㄣˊ 三個音節後，`candidates()[0]` 是「周杰倫」，consumes 是 3；接下來依序是 周、州、洲。
  - `test_choose_phrase`：選第 0 個之後，committed 是「周杰倫」，hasPending 為 false。
  - `test_choose_char_then_rest`：選「周」之後，候選列變成 結、節、傑；pending 是「ㄐㄧㄝˊㄌㄨㄣˊ」。
  - `test_association`：只打 ㄓㄡ 並選「周」之後，候選列是「末」、「杰倫」，而且都標記為聯想；選「杰倫」之後，committed 是「周杰倫」。
  - `test_association_cleared`：出現聯想之後按 ㄅ，聯想消失。
  - `test_space_commits`：緩衝區有 ㄓㄡ、沒有在組字時按空白鍵，committed 變成「周」。
  - `test_space_literal`：什麼都沒有時按空白鍵，committed 是一個空白字元。
  - `test_backspace_order`：先打 ㄓㄡ（已完成）再按 ㄐ，接著退格：第 1 次 pending 是「ㄓㄡ」；第 2 次 pending 是空的；已上屏「周」之後再退格，committed 是空的。
  - `test_buffer_overflow`：連續完成 9 個 ㄓㄡ，committed 以「周」開頭，而且緩衝區剩 8 個音節。
  - `test_mixed_text`：`insertText("Jay ")` 之後再用注音打「周」，committed 是「Jay 周」。
- [ ] **Step 2**：執行 `pwsh tools/test.ps1 -f test_zhuyin_engine`，預期 FAIL。
- [ ] **Step 3**：實作。
- [ ] **Step 4**：再跑一次，預期 PASS。全部 native 測試也要一起跑一次（`pwsh tools/test.ps1`），全部 PASS。
- [ ] **Step 5**：Commit `feat(zhuyin): phrase IME engine with associations`

### Task 11：字型與圖示，加上 Flash 預算關卡

**Files:**
- Create: `tools/gen_fonts.py`、`assets/fonts/font_cjk_16.c`、`font_latin_12.c`、`font_latin_14.c`、`font_latin_18.c`、`font_latin_18b.c`、`font_icons_22.c`、`font_icons_28.c`、`assets/fonts/fonts.h`、`include/icons.h`
- Modify: `assets/LICENSES.md`

**Interfaces:**
- Produces：
  - `fonts.h` 宣告 `extern const lv_font_t font_cjk_16, font_latin_12, font_latin_14, font_latin_18, font_latin_18b, font_icons_22, font_icons_28;`
  - 每個英文字型的後備字型都是 `font_cjk_16`，在產生字型時就用 `lv_font_conv --lv-fallback font_cjk_16` 寫進去。
  - `icons.h` 用 `#define ICON_<NAME> "\xEE\x80\xB7"` 的形式定義 UTF-8 字串，code point 從 `MaterialIcons-Regular.codepoints` 查。需要的名稱：`play_arrow pause skip_previous skip_next favorite favorite_border volume_up volume_off menu search smartphone library_music music_note shuffle repeat repeat_one backspace arrow_back chevron_right chevron_left devices computer speaker tv check refresh wifi brightness_high touch_app logout settings album person queue_music cloud_off warning keyboard_hide qr_code`。

- [ ] **Step 1**：把 Noto Sans CJK TC 的 Regular 和 Bold OTF、Material Icons 的 TTF 和 codepoints 下載到 `.downloads/fonts/`。
- [ ] **Step 2：`tools/gen_fonts.py`**，透過 `npx lv_font_conv` 產生字型。
  - `font_cjk_16`：Regular，`--size 16 --bpp 2 --format lvgl`，字元來自 `assets/charset.txt`（用 `--symbols` 或 `--range`；數量太多時分批）。**不加** `--no-compress`。
  - `font_latin_*`：12、14、18 用 Regular，18b 用 Bold，範圍是 0x20–0x17F 加 0x2000–0x206F，bpp 4，加上 `--lv-fallback font_cjk_16`。
  - 產生完之後修改 `lv_conf.h`：`LV_FONT_DEFAULT` 改成 `&font_latin_14`（用 `LV_FONT_CUSTOM_DECLARE` 宣告），並把 `LV_FONT_MONTSERRAT_14` 設 0。
  - `font_icons_22/28`：只收錄 `icons.h` 用到的 code point，bpp 4。
  - 腳本同時產生 `icons.h`，並印出每個檔案的大小。
- [ ] **Step 3：Flash 預算關卡**
  - 在 `main.cpp` 暫時引用所有字型和字典（例如把指標存進一個 `volatile` 陣列），避免被 linker 丟掉。
  - 執行 `pio run -e cyd2usb`，記下 Flash 用量。
  - **通過標準**：用量 ≤ 3.2 MB（分割區 3.94 MB，要保留後面程式碼的空間）。
  - 超過時照 spec 3.3 的順序刪減：先把詞庫縮到 30,000 詞，再刪掉常用 3,500 字以外的 GB2312 字，最後才刪韓文。每刪一步就重跑一次並記錄。
- [ ] **Step 4**：在 `assets/LICENSES.md` 加上 OFL 和 Apache 2.0 的授權聲明。
- [ ] **Step 5**：Commit `feat(assets): CJK/Latin/icon fonts within flash budget`

### Task 12：NVS 儲存、WiFi 管理和設定網頁

**Files:**
- Create: `src/sys/wifi_mgr.h/.cpp`、`src/sys/portal.h/.cpp`、`src/sys/portal_html.h`
- Modify: `src/sys/storage.cpp`

**Interfaces:**
- Consumes：Task 4 的 `isValidClientId`、`makeCodeVerifier`、`codeChallengeS256`、`buildAuthorizeUrl`、`parseCallback`。
- Produces：
  - WiFi：
    - `enum class WifiState { NoConfig, Connecting, Connected, Failed };`
    - `void wifi_begin();`：NVS 有 WiFi 資料就連線，沒有就是 NoConfig。
    - `WifiState wifi_state();`
    - `void wifi_start_ap(const char* ssid);`：開 AP 和 DNSServer（captive portal）。
    - `bool wifi_time_synced();`
  - 設定網頁：
    - `enum class PortalMode { Off, WifiSetup, Login };`
    - `void portal_start(PortalMode);`：只有這時候才開 WebServer 和 mDNS（`cyd.local`）。
    - `void portal_stop();`
    - `void portal_loop();`：由 net 工作呼叫。
    - `using AuthCodeHandler = std::function<void(const std::string& code, const std::string& verifier)>;`
    - `void portal_on_auth_code(AuthCodeHandler);`
  - AP 名稱是 `CYD-Spotify-XXXX`，XXXX 是 MAC 位址最後 2 bytes 的 hex。
  - 網頁分成三步：
    1. 建 Spotify App 的說明，Redirect URI 顯示 `http://127.0.0.1:8989/login`，旁邊有複製按鈕。
    2. Client ID 輸入框，格式不對就用紅字提示。
    3. 「登入 Spotify」按鈕，開新分頁進 authorize 網址；下面有貼網址的輸入框，說明照抄「看到無法連線時，把網址列整串複製下來，貼回這裡」。
  - 貼上網址後，依 `parseCallback` 的結果顯示訊息：
    - `StateMismatch`：「這是另一次登入的網址，請重新按『登入 Spotify』」
    - `AuthError`：「Spotify 拒絕了登入：{error}」
    - `MissingCode` 或 `Malformed`：「看不出登入結果，請確認貼的是整串網址」
    - 如果 CYD 重開機導致 verifier 不見，訊息是「CYD 剛重新啟動過，請重新按『登入 Spotify』」。
  - 頁面樣式內嵌成 CSS 字串，不從網路載入任何東西。

- [ ] **Step 1**：實作 `wifi_mgr`。用 `WiFi.setSleep(false)`；斷線後自動重連，間隔 5 s 起跳，最長 60 s。
- [ ] **Step 2**：實作 `portal` 和 `portal_html.h`，用 `WebServer`、`DNSServer`、`ESPmDNS`。`state` 和 `verifier` 只放在 RAM。
- [ ] **Step 3**：`pio run -e cyd2usb` 要成功。
- [ ] **Step 4**：Commit `feat(sys): WiFi manager and on-demand setup portal`

### Task 13：Spotify 登入和 API 用戶端

**Files:**
- Create: `src/spotify/auth.h/.cpp`、`src/spotify/api.h/.cpp`

**Interfaces:**
- Consumes：`Https`（Task 3）、`TokenState`／`applyTokenResponse`／`needsRefresh`（Task 5）、`decide`（Task 5）、`fromJson`／`*Filter`（Task 7）、`storage`（Task 2）。
- Produces：
  - 登入：
    - `bool auth_load();`：從 NVS 載入 refresh token、Client ID 和授權時間。
    - `TokenApply auth_exchange(const std::string& code, const std::string& verifier);`
    - `bool auth_ensure_fresh();`：只在需要時才更新 token。
    - `const char* auth_bearer();`
    - `void auth_logout();`
    - `const TokenState& auth_state();`
  - API：`class Api { public: explicit Api(Https&); … }`，方法列在下面。
    - 每個方法都回傳 `ApiResult { ErrorKind kind; uint32_t delayMs; }`，成功時 kind 是 `None`。
    - 內部依 `decide()` 的結果處理重試、更新 token 和等待。
    - 收到 `QuotaExceeded` 或重試次數用完的 `RateLimited` 時，把 delayMs 傳給呼叫端，讓 backend 暫停輪詢。
    - 方法清單：

      ```
      ApiResult getPlayback(Playback&);
      ApiResult getDevices(std::vector<Device>&);
      ApiResult play(); ApiResult pause(); ApiResult next(); ApiResult previous();
      ApiResult seek(uint32_t ms); ApiResult setVolume(uint8_t pct);
      ApiResult setShuffle(bool); ApiResult setRepeat(RepeatMode);
      ApiResult isLiked(const std::string& trackUri, bool& out);
      ApiResult setLiked(const std::string& trackUri, bool liked);
      ApiResult myPlaylists(uint32_t offset, Page&);
      ApiResult playlist(const std::string& id, DetailHeader&);
      ApiResult playlistItems(const std::string& id, uint32_t offset, Page&); // 404 → kind=NotFound
      ApiResult savedTracks(uint32_t offset, Page&);
      ApiResult recentlyPlayed(Page&);
      ApiResult album(const std::string& id, DetailHeader&);
      ApiResult albumTracks(const std::string& id, uint32_t offset, Page&);
      ApiResult artist(const std::string& id, DetailHeader&);
      ApiResult artistAlbums(const std::string& id, uint32_t offset, Page&);
      ApiResult search(const std::string& q, SearchResults&);
      ApiResult searchMore(const std::string& q, ItemType type, uint32_t offset, Page&);
      ApiResult playContext(const std::string& contextUri, const std::string& offsetUri);
      ApiResult playUris(const std::vector<std::string>& uris);
      ApiResult queue(const std::string& uri);
      ApiResult transfer(const std::string& deviceId);
      ```

    - 各端點的 path 和參數照 spec 6.2，全部集中在 `api.cpp` 檔案開頭的常數區。

- [ ] **Step 1**：實作 `auth`。
  - 用 `accounts.spotify.com` 和 `POST /api/token`，Content-Type 是 `application/x-www-form-urlencoded`。
  - 只要拿到新的 refresh token 就**立刻**寫進 NVS。
- [ ] **Step 2**：實作 `Api`。每個請求開始前都先呼叫 `auth_ensure_fresh()`。
- [ ] **Step 3**：在 `platformio.ini` 加上 `[env:cyd2usb_dev]`，用 `extends = env:cyd2usb`，`build_flags = ${env:cyd2usb.build_flags} -DDEV_SHELL`。在 `main.cpp` 暫時加一個開發用的序列指令列，只在 `DEV_SHELL` 時編譯。
  - `login`：啟動設定網頁的 Login 模式。
  - `pb`：印出 `getPlayback` 的結果。
  - `next`：下一首。
  - `search 周杰倫`：印出各類的前 3 筆。
- [ ] **Step 4**：`pio run -e cyd2usb` 和 `pio run -e cyd2usb_dev` 都要成功。
- [ ] **Step 5**：Commit `feat(spotify): PKCE auth with rotation and Web API client`

### Task 14：Backend 工作、指令與事件、輪詢和圖片管線 → 發出 CP3

**Files:**
- Create: `src/app/commands.h`、`src/app/events.h`、`src/app/backend.h/.cpp`
- Modify: `src/app/images.cpp`

**Interfaces:**
- Produces：
  - 指令：
    - `enum class CmdType : uint8_t { PlayPause, Next, Prev, Seek, SetVolume, ToggleShuffle, CycleRepeat, ToggleLike, PlayContext, PlayUris, Queue, LoadLibrary, LoadDetail, LoadMore, Search, SearchMore, LoadDevices, Transfer, LoadThumb, Activity, StartLogin, Logout, SetBrightness };`
    - `struct Command { CmdType type; int32_t a = 0; int32_t b = 0; char s1[96] = {}; char s2[160] = {}; std::vector<std::string>* uris = nullptr; };`
    - `uris` 由接收方負責 `delete`。`s2` 用來放搜尋字串。
  - 事件：
    - `enum class EvtType : uint8_t { Playback, Cover, Liked, PageLoaded, DetailLoaded, SearchLoaded, Devices, Error, Online, Offline, NeedsLogin, LoginOk, PortalInfo };`
    - `struct Event { EvtType type; int32_t a = 0; void* payload = nullptr; };`
    - `payload` 由接收方 `delete`。各事件的 payload 型別：
      - Playback：`Playback*`
      - Cover：沒有 payload，`a` 為 0 代表主封面，其他值代表縮圖 slot+1
      - Liked：沒有 payload，`a` 為 1 代表已按愛心
      - PageLoaded：`PageEvt*`，也就是 `{ uint16_t requestId; Page page; }`
      - DetailLoaded：`DetailEvt*`，也就是 `{ uint16_t requestId; DetailHeader header; Page firstPage; }`
      - SearchLoaded：`SearchResults*`
      - Devices：`std::vector<Device>*`
      - Error：`std::string*`，內容是 toast 文字
      - PortalInfo：`std::string*`，內容是網址
  - 對外函式：
    - `void backend_start();`：在 core 0 建立工作，stack 12 KB，佇列各 16 格。
    - `bool backend_send(const Command&);`：UI 這邊呼叫，不會阻塞，佇列滿了回傳 false。
    - `bool backend_poll(Event& out);`：UI 在 `loop()` 裡把事件全部讀完。
    - `uint16_t backend_next_request_id();`

    `requestId` 讓 UI 可以丟掉過期的回應，例如使用者已經離開那一頁才回來的資料。
- 行為：
  - **開機**：`auth_load()` 失敗、或 token 套用結果是 `NeedsRelogin` 時，送出 `NeedsLogin`，並啟動設定網頁的 Login 模式，同時送 `PortalInfo`；登入成功後送 `LoginOk`，並關掉設定網頁。
  - **輪詢**：間隔用 `pollIntervalMs(screenPowerFor(閒置時間, isPlaying), isPlaying)`。閒置時間從最後一次 `Activity` 指令算起；如果原本是調暗或關閉狀態，收到 `Activity` 後立刻輪詢一次。
  - **曲目換了**（`itemId` 改變）：依序抓封面，再抓愛心狀態。
  - **控制指令**：先送出一個已經改好預期結果的 `Playback` 給 UI（樂觀更新），500 ms 後再真的輪詢一次。
  - **錯誤**：用 `errorToast` 轉成 toast 文字，透過 Error 事件送出。
  - **429**：`QuotaExceeded` 或 `RateLimited` 時，在 delayMs 內暫停輪詢。
  - **WiFi**：斷線送 `Offline`，恢復送 `Online`。
  - **縮圖**：`LoadThumb` 的參數 `a` 是 slot，`s1` 是網址；同一時間最多只有一張在下載，完成後送出 `Cover` 事件，`a` 設成 slot+1（`a` 為 0 代表主封面）。

- [ ] **Step 1**：實作上述內容。在 `DEV_SHELL` 模式下，序列輸出要印出每個事件。
- [ ] **Step 2**：`pio run -e cyd2usb` 要成功，記錄大小。
- [ ] **Step 3**：Commit `feat(app): backend task, command/event queues, polling`
- [ ] **Step 4：發出 CP3**（用 `pio run -e cyd2usb_dev -t upload` 燒錄開發版韌體）。

  請使用者：
  - 燒錄後，在序列埠輸入 `login`，用手機打開 `http://cyd.local` 完成整個登入流程。
  - 在手機上播一首歌，貼回序列輸出，確認有 `Playback` 事件、歌名正確、`heap min` 至少 30 KB。
  - 輸入 `next`，確認手機切到下一首。
  - 輸入 `search 周杰倫`，確認有結果。

  **通過標準**：以上四項都成功，而且過程中沒有重開機。

### Task 15：UI 框架（主題、路由、共用元件、設定畫面、省電）

**Files:**
- Create: `src/ui/theme.h/.cpp`、`src/ui/router.h/.cpp`、`src/ui/widgets.h/.cpp`、`src/ui/screens.h`、`src/ui/setup_screens.cpp`、`src/ui/drawer.cpp`
- Modify: `src/main.cpp`（換成正式版的 `setup()` 和 `loop()`）

**Interfaces:**
- Produces：
  - 路由：
    - `enum class ScreenId { NowPlaying, Library, Detail, Search, Keyboard, Devices, Settings, Setup, Relogin };`
    - `void router_init();`
    - `void router_show(ScreenId, const void* arg = nullptr);`
    - `void router_back();`
    - `void router_dispatch(const Event&);`：把事件交給目前的畫面，`Error`、`Offline`、`Online`、`NeedsLogin`、`LoginOk`、`PortalInfo` 這幾種由路由自己處理。
  - `screens.h`：每個畫面都提供 `lv_obj_t* <name>_create(); void <name>_on_event(const Event&); void <name>_on_show(const void* arg);`。
  - 共用元件：
    - `void ui_toast(const std::string&);`：底部顯示 2.5 s。
    - `void ui_offline_banner(bool show);`
    - `lv_obj_t* ui_top_bar(lv_obj_t* parent, const char* leftIcon, const char* title, const char* rightIcon, lv_event_cb_t left, lv_event_cb_t right);`
    - `lv_obj_t* ui_list_row(lv_obj_t* list, const ListRow&, int8_t thumbSlot);`
    - `void ui_drawer_open();`
  - 主題：
    - `void theme_init();`：套用 Global Constraints 的顏色。
    - `extern const lv_font_t* FONT_BODY;`（latin_14）、`FONT_SMALL`（latin_12）、`FONT_TITLE`（latin_18b）、`FONT_ICON`（icons_22）、`FONT_ICON_L`（icons_28）。
- 設定與重新登入畫面（`setup_screens.cpp`）：
  - **WiFi 設定**：AP 名稱加上 QR code，QR 內容是 `WIFI:T:nopass;S:<ssid>;;`。
  - **登入**：標題「登入 Spotify」，下面是 `http://cyd.local` 和 IP，加上設定網址的 QR code。
  - **重新登入**：標題「需要重新登入」，其他同上。
- 選單（`drawer.cpp`）：寬 150 px，從右邊滑入，動畫 200 ms。項目有播放中、資料庫、搜尋、裝置、設定，左邊各有對應圖示。點遮罩就關閉。
- 省電：
  - UI 計算閒置時間，用 `screenPowerFor` 決定背光：On 用設定的亮度、Dimmed 用 10%、Off 用 0。
  - 只要有觸碰就送出 `Activity`。如果原本不是 On，這次觸碰**不要**傳給畫面上的元件（在 indev read 的 callback 裡吃掉）。

- [ ] **Step 1**：實作。`main.cpp` 的 `loop()` 依序做三件事：`display_tick()`、讀完所有 `backend_poll`、`router_dispatch`。
- [ ] **Step 2**：`pio run -e cyd2usb` 要成功。
- [ ] **Step 3**：Commit `feat(ui): theme, router, widgets, setup screens, drawer, power`

### Task 16：① 正在播放

**Files:**
- Create: `src/ui/now_playing.cpp`

**Interfaces:**
- Consumes：`Playback` 事件、`Cover` 事件、`Liked` 事件、`PlaybackClock`（Task 5）、`images_cover()`（Task 3）。

- [ ] **Step 1**：照 v3 ① 實作，座標都以 320×240 為準。
  - 封面：(10,10) 132×132。
  - 歌名：從 x=154 開始，用 `FONT_TITLE`，太長時用 `LV_LABEL_LONG_SCROLL_CIRCULAR` 跑馬燈。
  - 歌手和專輯：`FONT_BODY` 和 `FONT_SMALL`。
  - 裝置那一行：y=96，前面放 smartphone 圖示。
  - 隨機和重複：y=114，開啟時是綠色；重複模式是單曲時，圖示換成 `repeat_one`。
  - 選單按鈕：右上 28×28。
  - 進度條：y=152，可以點或拖，放開時才送 Seek。
  - 底下一排按鈕：y=182，依序是愛心（36）、上一首（40）、播放/暫停（48，白底圓形）、下一首（40）、音量（36）。
- [ ] **Step 2**：互動行為。
  - **音量**：點了跳出 160×40 的滑桿。拖動中最多每 300 ms 送一次 SetVolume，放開時再送一次。`supportsVolume` 為 false 時，音量按鈕變灰而且不能點。
  - **進度**：用 `lv_timer` 每 500 ms 依 `PlaybackClock` 更新進度條和時間文字，格式是 `m:ss`。
  - **在播 Podcast**：愛心隱藏。
  - **沒有在播**（`hasItem` 為 false）：整個畫面換成置中的「沒有正在播放」，加一顆「選擇裝置」按鈕，按了打開裝置畫面。
  - **登入快到期**（`loginExpiryWarning` 為真）：在選單按鈕左邊顯示一個 `warning` 小圖示。
- [ ] **Step 3**：`pio run -e cyd2usb` 要成功。
- [ ] **Step 4**：Commit `feat(ui): now playing screen`

### Task 17：③ 資料庫、④ 歌單／專輯／歌手頁面

**Files:**
- Create: `src/ui/library.cpp`、`src/ui/detail.cpp`

**Interfaces:**
- Consumes：`PageLoaded`、`DetailLoaded` 事件，`ui_list_row`，`LoadThumb` 指令。
- Produces：
  - `struct DetailArg { ItemType type; char id[64]; char uri[96]; };`：傳給 `router_show(ScreenId::Detail, &arg)`。

- [ ] **Step 1：資料庫**
  - 頂部列：左邊選單、標題「資料庫」、右邊音符（點了回到正在播放）。
  - 三個分頁：歌單、喜歡的歌、最近播放。
  - **捲動**：捲到剩不到 5 列時送出 `LoadMore`。**最多保留 150 列**，超過時把最上面的刪掉，避免 RAM 用光。
  - **縮圖**：只幫看得到的列發 `LoadThumb`。縮圖格子用輪流的方式循環使用，總共 `kThumbSlots` 個。
  - **點了以後**：
    - 歌單：進入詳細頁。
    - 「喜歡的歌」或「最近播放」裡的歌：送出 `PlayUris`，從點的那首開始，最多 50 首。
- [ ] **Step 2：詳細頁**
  - 頂部列：返回、標題、音符。
  - 標頭：48×48 封面、名稱、「N 首」，以及「播放」和「隨機播放」兩顆按鈕。
  - **歌單或專輯**：點一首歌送出 `PlayContext(uri, 那首歌的 uri)`；長按送出 `Queue`，並顯示 toast「已加入待播清單」。
  - **歌單讀不到曲目**（`itemsReadable` 為 false）：只顯示標頭和「這個歌單只能整個播放」。
  - **歌手**：「播放」送出 `PlayContext(spotify:artist:id, "")`；下面列出專輯和單曲，點了進入專輯頁。
  - **隨機播放**：先送 `ToggleShuffle`（如果目前沒開），再送 `PlayContext`。
- [ ] **Step 3**：`pio run -e cyd2usb` 要成功。
- [ ] **Step 4**：Commit `feat(ui): library and detail screens`

### Task 18：⑤ 鍵盤、⑥ 搜尋結果

**Files:**
- Create: `src/ui/keyboard.cpp`、`src/ui/search.cpp`

**Interfaces:**
- Consumes：`zy::Engine`（Task 10），載入 `zhuyin_dict_blob`；`SearchLoaded` 事件、`PageLoaded` 事件（搜尋載入更多）。

- [ ] **Step 1：鍵盤**，照 v3 ⑤ 的排列。
  - 頂部：輸入框，已上屏的文字後面接著 pending，pending 加綠色底線。下面是候選列（高 24 px，左右翻頁）。
  - 鍵盤區每排高 30 px：
    - 第 1 排：ㄅ ㄉ ˇ ˋ ㄓ ˊ ˙ ㄚ ㄞ ㄢ ㄦ
    - 第 2 排：ㄆ ㄊ ㄍ ㄐ ㄔ ㄗ ㄧ ㄛ ㄟ ㄣ，加退格
    - 第 3 排：ㄇ ㄋ ㄎ ㄑ ㄕ ㄘ ㄨ ㄜ ㄠ ㄤ，加「清除」
    - 第 4 排：ㄈ ㄌ ㄏ ㄒ ㄖ ㄙ ㄩ ㄝ ㄡ ㄥ，加「取消」
    - 第 5 排：「中/英」、「123」、「一聲（空白）」、「搜尋」（綠色）
  - 英文模式是 QWERTY 加 Shift，123 模式是數字和 `- _ . , ' & ! ? ( ) / :`。這兩種模式的空白鍵就是一般空白。
  - 用 `lv_buttonmatrix` 實作，每種模式各一張排列表。
  - 「搜尋」：如果還有沒選的注音，先自動選第一個候選，再送出 `Search` 並跳到結果頁。
  - 「取消」：回到上一頁。
- [ ] **Step 2：搜尋結果**
  - 頂部列：返回、搜尋框（顯示目前的字，點了回到鍵盤並 `setText`）、音符。
  - 四個分頁：歌曲、歌手、專輯、歌單。切換分頁只是換顯示的資料。
  - 捲到底時，送出 `SearchMore`（帶目前分頁的類型和 offset）。
  - 點歌曲送出 `PlayUris([該首])`，點其他類型進入詳細頁。
- [ ] **Step 3**：`pio run -e cyd2usb` 要成功。
- [ ] **Step 4**：Commit `feat(ui): zhuyin keyboard and search results`

### Task 19：⑦ 裝置、⑧ 設定

**Files:**
- Create: `src/ui/devices.cpp`、`src/ui/settings.cpp`

- [ ] **Step 1：裝置**
  - 頂部列：選單、「播放裝置」、重新整理按鈕（送出 `LoadDevices`）。
  - 每一列高 42 px，左邊是依類型的圖示（Smartphone、Computer、Speaker 或 TV，其他類型用 devices 圖示）。
  - 正在播放的裝置用綠色，右邊打勾，副標寫「播放中」。`isRestricted` 的裝置變灰而且不能點。
  - 點一台裝置送出 `Transfer`。
  - 底部的提示照 Global Constraints 的文案。
- [ ] **Step 2：設定**
  - **WiFi**：顯示 SSID 和訊號強弱。點了跳出確認框，確認後清掉 WiFi 設定並重新開機進入 AP 模式。
  - **亮度**：滑桿 10–100，送出 `SetBrightness`，並存進 NVS。
  - **觸控校正**：呼叫 `touch_calib_run()`，完成後重建目前的畫面。
  - **登出 Spotify**：確認後送出 `Logout`。
  - 底部顯示：`版本 {FW_VERSION} · 登入將於 {date} 到期`。設定網頁開著的時候，再加上網址。
- [ ] **Step 3**：`pio run -e cyd2usb` 和 `pio run -e cyd` 都要成功。執行 `pwsh tools/test.ps1`，全部 PASS。
- [ ] **Step 4**：Commit `feat(ui): devices and settings screens`

### Task 20：README、驗收清單、正式版韌體 → 發出 CP4

**Files:**
- Create: `docs/acceptance.md`
- Modify: `README.md`

- [ ] **Step 1：`README.md`**，內容包括：
  - 怎麼分辨板子：雙孔的用 `cyd2usb`，只有 micro-USB 的用 `cyd`；顏色不對就換另一個。
  - 燒錄指令：`pio run -e cyd2usb -t upload`。
  - 第一次設定的步驟。
  - 建立 Spotify App 的步驟（Task 6 已經寫過）。
  - 已知限制：
    - 手機必須正在播或剛播過。
    - 每 180 天要重新登入。
    - Spotify 官方歌單只能整個播放。
    - 歌手頁面沒有熱門歌曲。
    - 只能用 USB 更新韌體。
- [ ] **Step 2：`docs/acceptance.md`**：把 spec 6.10 的 7 項實機驗收寫成勾選清單，每一項都寫明怎麼操作、預期看到什麼。另外加一項：連續使用 30 分鐘，每 5 分鐘記錄一次 `heap min`。
- [ ] **Step 3**：執行 `pio run -e cyd2usb`（不加 DEV_SHELL）和 `pwsh tools/test.ps1`，記下 Flash 用量和測試結果。
- [ ] **Step 4**：Commit `docs: README and acceptance checklist`
- [ ] **Step 5：發出 CP4**：請使用者照 `docs/acceptance.md` 逐項驗收，回報每一項的結果。失敗的項目回到對應的 task 修正。
