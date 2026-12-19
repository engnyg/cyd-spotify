# CYD Spotify 遙控器 — 設計文件

- 日期：2026-12-19
- 狀態：已納入 reviewer 意見和使用者回答，等待使用者核准
- 參考來源：[crmne/spotifast](https://github.com/crmne/spotifast)（Rust + egui 桌面 Spotify 客戶端）
- 已核准的畫面草圖：[assets/2026-12-19-cyd-screens-v3.html](assets/2026-12-19-cyd-screens-v3.html)（用瀏覽器打開，8 個畫面，實機 320×240 放大 1.3 倍）

---

## 1. 目的與動機

把 spotifast 的「遙控 Spotify」功能移植到 **ESP32-2432S028R（俗稱 CYD，Cheap Yellow Display）**。

使用情境：使用者的**藍牙音響跟手機配對**，由**手機**播放 Spotify。CYD 放在桌上當觸控遙控器和「正在播放」螢幕。不用拿起手機，就能看現在播什麼、切歌、調音量、瀏覽自己的資料庫，也能用**注音**搜尋並播放。

CYD **不會**發出聲音，也**不會**連藍牙音響。這是使用者在比較過下列方案後做的選擇（見第 4 節）。

## 2. 目標、非目標、反目標

**目標**
1. 正在播放：封面、歌名、歌手、專輯、進度；可以播放／暫停、上一首／下一首、快轉、音量、隨機、重複、按愛心。
2. 瀏覽：自己的歌單、喜歡的歌、最近播放；歌單、專輯、歌手頁面；點一首歌就播。
3. 搜尋：用大千注音鍵盤的**詞語輸入**、英文 QWERTY、數字符號鍵盤打字，在 Spotify 上搜尋歌曲、歌手、專輯和歌單。
4. 播放裝置：列出 Spotify 認得的裝置，切換要在哪一台播放。
5. 設定：WiFi、亮度、觸控校正、登出。
6. 一般使用時，只在第一次設定（以及 Spotify 規定的每 180 天）需要用到手機或電腦的瀏覽器。

**非目標（這一版不做）**
- 在 CYD 上播放聲音，或讓 CYD 連藍牙音響。
- 無線韌體更新（OTA）。容量不夠，更新改用 USB（見 6.6）。
- Podcast、有聲書的瀏覽與搜尋。如果手機剛好在播 Podcast，正在播放畫面仍要能正常顯示。
- 編輯歌單、歌詞、好友動態、多個 Spotify 帳號、多語系介面（只做繁體中文）。

**反目標（就算功能都做出來，出現這些也算失敗）**
- 用非官方的 Spotify 協定或身分，例如 librespot、cspot，或 spotifast 用來播放的 Spotify 桌面版 Client ID。只能用使用者自己建立的開發者 App 和官方 Web API。
- 等網路的時候畫面凍住、觸控沒反應。
- 注音輸入難用到沒人想用。
- 除了 Spotify 本身的 180 天規定之外，還常常要重新登入。
- 介面用 emoji 當圖示（使用者明確不要）。

## 3. 限制

### 3.1 硬體：ESP32-2432S028R

| 項目 | 規格 |
|---|---|
| MCU | ESP32-WROOM-32：雙核 240 MHz、520 KB SRAM、**沒有 PSRAM** |
| Flash | 4 MB |
| 螢幕 | 2.8 吋 320×240，橫向使用。常見版本是 ILI9341；「雙 USB」版本（USB-C + micro-USB）是 ST7789，而且要反色 |
| 螢幕腳位 | HSPI：SCLK 14、MOSI 13、MISO 12、CS 15、DC 2；背光 GPIO 21（PWM） |
| 觸控 | XPT2046 電阻式，**獨立的 SPI**：CLK 25、MOSI 32、MISO 39、CS 33、IRQ 36 |
| 其他 | RGB LED（4、16、17，低電位亮）、光感 GPIO 34、microSD（VSPI）、喇叭 GPIO 26（本專案不用） |

**使用者的板子是「USB-C + micro-USB 雙孔」版本。** 實機測試確認它是 **ILI9341、不開反相（INVOFF）、BGR 色序**，橫向用 MADCTL 0x20。這跟 Bruce 韌體的 `CYD-2USB` 設定一致。原本寫的「ST7789 + 反色」是錯的，已經更正。這片面板讀不出控制器 ID（MISO 沒有回應）。`cyd2usb` 和 `cyd` 兩個環境目前設定相同，保留兩個是為了以後調整。

### 3.2 Spotify Web API（2026-12 的現況）

- **帳號**：開發者 App 的擁有者必須是 Premium；控制播放的 API 也只開放 Premium 帳號使用。使用者已知道這兩點。
- **等級**：免費的開發者等級（2026-12 起改名為 Personal tier）最多 5 個使用者，配額按開發者帳號計算。配額數字沒有公開。超過時回 `429`，帶 `Retry-After`；如果 body 的 `reason` 是 `QUOTA_EXCEEDED`，重試沒有用，要停到 `Retry-After` 時間過後再試。
- **Refresh token 有效期是 180 天**，從使用者授權那天起算，refresh 不會延長。過期會回 `invalid_grant`，只能重新登入。Token 端點有時會回新的 `refresh_token`；一旦回了，舊的就立刻失效，必須馬上換存新的。
- **Redirect URI** 必須是 HTTPS，或「迴路位址 IP + 埠號」的 HTTP（例如 `http://127.0.0.1:8989/login`）。不能用 `localhost`，也不能用區網 IP。所以 ESP32 沒辦法自己接收 OAuth 回呼（解法見 6.3）。
- **已被移除的 API**：`GET /artists/{id}/top-tracks`（歌手熱門歌曲）；`/me/tracks` 的 PUT／DELETE 和各種 `/contains`，改成統一的 `/me/library`；`/playlists/{id}/tracks` 改名為 `/playlists/{id}/items`。
- **讀不到曲目的歌單**：Spotify 官方編輯的歌單（例如 Daily Mix、Discover Weekly，ID 多半是 `37i9…`）讀曲目會回 `404`。2026-12 起，其他使用者建立、而且看得到的歌單可以讀。
- **搜尋**：`GET /search` 每種類型最多 `limit=10`。
- **`GET /me` 不再回傳 `product`**，沒辦法從 API 事先判斷是不是 Premium，只能等控制失敗時看 `403`。
- 依據：Spotify 的 Web API 變更記錄（2026 年 2、3、5、7、12 月）、refresh token 說明頁、redirect URI 說明頁。這些規則常變，所有端點都要集中在一個模組裡，方便以後修改。

### 3.3 Flash 預算（4 MB）

| 項目 | 估計 |
|---|---|
| Arduino 核心 + WiFi + TLS + HTTP + WebServer + mDNS + DNS | ~1.2 MB |
| LVGL 9 + 程式本身 | ~0.4 MB |
| 中日文字型 16 px、2 bpp、壓縮（約 2.2 萬字） | ~1.0 MB |
| 英文字型（多種大小）+ 圖示字型 | ~0.1 MB |
| 注音字表 + 詞庫 | ≤0.5 MB |
| **合計** | **~3.2 MB** |

結論：放不下 OTA 需要的兩個 app 分割區。改用單一大 app 分割區（約 3.8 MB）加 NVS。如果超出預算，**依序**刪減：先把詞庫縮到 3 萬詞，再縮小漢字範圍（只留 Big5 和 GB2312 收錄的字）。

### 3.4 RAM 預算（沒有 PSRAM，這是最大的風險）

開機後可用的 heap 大約 300 KB，WiFi 連上後大約剩 200 KB。主要開銷：
- 一條 TLS 連線約 40–50 KB。**同時只開一條連線**。
- LVGL：記憶體池約 64 KB，加上兩塊 320×20 的 RGB565 繪圖緩衝，共約 26 KB。
- 封面：一塊 132×132 的 RGB565 緩衝約 35 KB，**開機時就配置好**，避免記憶體碎片化。
- 清單縮圖：30×30 的 RGB565 每張約 1.8 KB，只快取看得到的幾列（上限約 8–10 張）。
- JSON：串流解析，並用 filter 只留需要的欄位。**絕不**把整個回應讀進記憶體。

**第一個里程碑就要實測**：同時跑 TLS、LVGL 和封面解碼時，最低剩餘 heap 至少要有 30 KB。

照上面的估計，加總起來已經很接近這條底線，所以需要一份刪減順序（我的決定，使用者可以改）。

**先做看不出差別的調整**，這幾項直接列為預設：
- LVGL 改用系統 `malloc`，不配置固定的 64 KB 記憶體池。
- 繪圖緩衝改成單塊 320×20，搭配 DMA。
- 減少 WiFi 的接收緩衝。
- mbedTLS 的輸出緩衝縮到 4 KB。
- **設定網頁和 mDNS 只在設定或重新登入的模式下開啟**，平常不常駐（見 6.3）。

**還是不夠時，才依序犧牲看得出差別的東西**：
1. 搜尋結果改成切到某個分頁時才抓那一類，不再一次抓四類。切分頁時會多等一下。
2. 縮圖快取縮小到只快取畫面上看得到的列。捲回去時要重新下載。
3. 拿掉清單的縮圖（③⑥），改用類型圖示。
4. 封面縮小，最小到 110 px。
5. 最後才放棄 keep-alive。每次按控制鍵會多約 1–2 秒，非不得已不做。

## 4. 方案（Approaches）

| 方案 | 做法 | 取捨 |
|---|---|---|
| A | 加一塊 ESP32-WROVER（有 PSRAM），跑 cspot 當 Spotify Connect 裝置，用 A2DP 推聲音給藍牙音響；CYD 當遙控器 | 便宜，ESP32 真的能連音響。但 cspot 是非官方的逆向實作，Spotify 一改協定就可能壞掉，還要多一塊板子 |
| **B（已選）** | **只用 CYD，用官方 Web API 遙控手機；藍牙音響照樣連手機** | 只要一塊板子、走官方 API、最穩、音質最好（由手機負責）。代價是手機要在附近，而且必須是「正在播或剛播過」的狀態 |
| C | 加一台 Raspberry Pi Zero 2 W，跑 Spotify 官方的 Soloist 並用藍牙連音響；CYD 當遙控器 | 官方而且穩定，但多一台 Linux 機器要維護，Soloist 每個版本只能用 90 天 |

已排除：
- 在 CYD 上直接跑 cspot：CYD 沒有 PSRAM，社群回報一播放就重開機。
- Raspberry Pi Pico 系列：RAM 更小，也沒有人移植過 cspot。
- 「初代 ESP32 + PSRAM + 自己接螢幕」的單板方案：螢幕、TLS、解碼、藍牙和 WiFi 全擠在一顆晶片上，記憶體和天線都撐不住。

使用者選 B：藍牙音響維持跟手機配對，桌上只放一塊 CYD。

## 5. 使用者已經決定的事

1. 用方案 B（只用 CYD，音響連手機）。
2. 功能範圍：正在播放、瀏覽、搜尋三項**全部**要做，而且搜尋要能打**注音**。
3. 畫面採 **v3 草圖**：全螢幕的正在播放畫面，右上角的選單按鈕從右邊滑出抽屜。8 個畫面都已核准。
4. 注音鍵盤用**大千標準排列**，跟電腦鍵盤一樣。
5. 注音採**詞語輸入**：可以連續打好幾個音再選詞，也有聯想字。
6. 圖示**不要用 emoji**，改用線條圖示。

## 6. 設計

### 6.1 架構

- **建置工具**：PlatformIO，搭配 pioarduino 平台（Arduino-ESP32 3.x / ESP-IDF 5.x）。
- **畫面**：LVGL 9.x。
- **螢幕與觸控驅動**：LovyanGFX（我的選擇）。它同時支援 ILI9341、ST7789，觸控也能接在獨立的 SPI 上，還支援 DMA。
- **兩個 FreeRTOS 工作**，結構照搬 spotifast 的 UI 執行緒加 backend 執行緒：
  - **UI 工作**（core 1）：LVGL、觸控、畫面狀態。**絕對不做網路 I/O。**
  - **Net 工作**（core 0）：WiFi、HTTPS、JSON、圖片下載與解碼、輪詢。
  - 兩者透過兩條佇列溝通：`Command`（UI → Net，例如 `Play`、`Next`、`Search{q}`、`OpenPlaylist{id}`）和 `Event`（Net → UI，例如 `PlaybackUpdated`、`SearchResults`、`Error{kind}`）。這對應到 spotifast `backend.rs` 的 Command／Event 設計。
- **模組對照**：

| spotifast | CYD 模組 | 說明 |
|---|---|---|
| `auth.rs` | `auth` | PKCE、token 交換與更新、存進 NVS |
| `api/client.rs` | `spotify_api` | HTTPS、Bearer、401 時更新 token 再重試一次、429、5xx 的 GET 在 800 ms 後重試一次 |
| `api/models.rs` | `models` | 精簡的 struct，只保留畫面要用的欄位，字串長度有上限 |
| `backend.rs` | `backend` | Command／Event、輪詢、播放狀態快取 |
| `ui/*.rs` | `ui/*` | 8 個畫面（見 6.4）+ toast + 鍵盤 |
| `images.rs` | `images` | 下載 JPEG、解碼、縮放、裁切、縮圖快取 |
| （無） | `ime` | 注音詞語輸入引擎（全新） |
| （無） | `portal` | AP 模式的設定頁和登入網頁（全新） |
| `credentials.rs` | `storage` | NVS 包裝 |

### 6.2 功能與 API 對照

| 功能 | Endpoint |
|---|---|
| 正在播放 | `GET /me/player?additional_types=track,episode`（回 204 代表沒有在播） |
| 播放／暫停 | `PUT /me/player/play`、`PUT /me/player/pause` |
| 上一首／下一首 | `POST /me/player/previous`、`POST /me/player/next` |
| 快轉 | `PUT /me/player/seek?position_ms=` |
| 音量 | `PUT /me/player/volume?volume_percent=`（`device.supports_volume` 為 false 時停用） |
| 隨機／重複 | `PUT /me/player/shuffle?state=`、`PUT /me/player/repeat?state=off|context|track` |
| 愛心狀態 | `GET /me/library/contains?uris=spotify:track:…` |
| 按／取消愛心 | `PUT /me/library?uris=…`、`DELETE /me/library?uris=…` |
| 我的歌單 | `GET /me/playlists?limit=50&offset=` |
| 歌單內容 | `GET /playlists/{id}`、`GET /playlists/{id}/items?limit=50&offset=&additional_types=track` |
| 喜歡的歌 | `GET /me/tracks?limit=50&offset=` |
| 最近播放 | `GET /me/player/recently-played?limit=50` |
| 專輯 | `GET /albums/{id}`、`GET /albums/{id}/tracks` |
| 歌手 | `GET /artists/{id}`、`GET /artists/{id}/albums?include_groups=album,single&limit=10&offset=`（`limit` 上限 10，實測） |
| 搜尋 | `GET /search?q=&type=track,artist,album,playlist&limit=10&offset=`（不帶 `market`：`from_token` 需要 `user-read-private` 權限，實測回 403） |
| 播放某個 context | `PUT /me/player/play`，body 帶 `{context_uri, offset:{uri}}` 或 `{uris:[…]}` |
| 加入待播 | `POST /me/player/queue?uri=` |
| 裝置清單 | `GET /me/player/devices` |
| 切換裝置 | `PUT /me/player`，body 帶 `{device_ids:[id], play:true}` |
| 登入 | `https://accounts.spotify.com/authorize`、`POST https://accounts.spotify.com/api/token` |

**Scopes**：`user-read-playback-state user-modify-playback-state user-read-currently-playing user-read-recently-played playlist-read-private playlist-read-collaborative user-library-read user-library-modify`

### 6.3 第一次設定與登入

1. **第一次開機**（NVS 裡沒有 WiFi 資料）：**直接在 CYD 螢幕上選 WiFi**（使用者 2026-12-19 決定，取代原本的 AP captive portal）。
   - 螢幕列出掃描到的 2.4 GHz 網路，依訊號強弱排序，每一列顯示名稱、訊號格數和鎖頭圖示。另有「重新掃描」和「手動輸入名稱」。
   - 點了加密的網路，就用螢幕上的 QWERTY 和 123 鍵盤輸入密碼（跟 ⑤ 搜尋用的是同一套鍵盤元件），可以切換顯示密碼。
   - 連線失敗時顯示原因（密碼錯誤或找不到網路），讓使用者重試。
   - 連線成功後把 SSID 和密碼存進 NVS。
2. **連上 WiFi 後**：先跑 SNTP 對時（TLS 驗證憑證需要正確時間）。再開 mDNS `cyd.local`。螢幕顯示 `http://cyd.local` 和 IP 位址，加上 QR code（LVGL 內建 QR 元件）。
3. **設定網頁**：
   - 第一步：教使用者到 Spotify for Developers 建 App，Redirect URI 註冊成 **`http://127.0.0.1:8989/login`**（跟 spotifast 一樣，用過 spotifast 的人可以直接沿用同一個 App）。
   - 第二步：貼上 Client ID。CYD 會檢查格式是不是 32 個十六進位字元。
   - 第三步：按「登入 Spotify」。CYD 產生 PKCE 的 `code_verifier`（以及用 S256 算出的 `code_challenge`）和 `state`，存在 RAM，然後讓瀏覽器打開 authorize 網址。
4. **登入後**：瀏覽器會跳到 `http://127.0.0.1:8989/login?code=…&state=…`，因為沒有東西在聽，頁面會顯示「無法連線」，**這是正常的**。設定頁要先寫清楚：「看到無法連線時，把網址列整串複製下來，貼回這裡」。
5. **CYD 收到貼上的網址**：解析出 `code` 和 `state`，比對 `state`，再 POST 到 token 端點（`grant_type=authorization_code`，帶 `client_id`、`code`、`redirect_uri`、`code_verifier`，不需要 secret）。把 refresh token、Client ID、授權時間存進 NVS。
6. **之後的運作**：access token 在到期前 90 秒自動更新。回應裡有新的 `refresh_token` 就立刻寫回 NVS；遇到 `401` 先更新 token 再重試一次。
7. **到期提醒**：
   - 設定頁和設定畫面都顯示「登入將於 YYYY-MM-DD 到期」。到期前 14 天，正在播放畫面會出現一個小提醒圖示。
   - 收到 `invalid_grant` 時，改顯示「需要重新登入」畫面，附上 QR code 和網址，引導使用者重跑第 3 到 5 步。
8. 如果 CYD 在第 3 到 5 步之間重開機，`code_verifier` 會不見，使用者要從第 3 步重來。網頁要能看出這個狀態並提示。
9. **設定網頁只在需要時開啟**（我的決定，為了省 RAM）。網頁伺服器和 mDNS 只在下列情況執行，登入成功後就關閉：
   - 還沒登入時
   - 需要重新登入時
   - 在 ⑧ 按了登出之後

### 6.4 畫面與行為

畫面外觀以已核准的 **v3 草圖**為準。圖示用 Google Material Symbols（Apache 2.0），轉成 LVGL 的圖示字型。配色是深色底（#121212），強調色是綠色。

**① 正在播放**（開機後的主畫面）
- 左邊封面 132×132。右上是歌名（太長就跑馬燈）、歌手、專輯，再下面是正在播放的裝置名稱、隨機、重複。右上角是選單按鈕。下方是進度條（可以點或拖，放開時送出 seek），最底下一排是愛心、上一首、播放/暫停、下一首、音量。
- **進度條**：兩次輪詢之間由 CYD 自己推算，看起來是連續走的。
- **音量**：點了會跳出滑桿。放開時送出，拖動中最多每 300 ms 送一次。
- **重複**：點一下依序切換 off → context → track。
- **在播 Podcast 時**：歌手那一行改顯示節目名稱，並隱藏愛心。
- **沒有在播時**（回 204，或找不到正在播放的裝置）：顯示「沒有正在播放」，加一顆「選擇裝置」按鈕，按了跳到 ⑦。
- **按下任何控制鍵**：畫面先樂觀地更新，約 500 ms 後再跟 Spotify 同步一次確認（官方說明播放類 API 的執行順序不保證）。

**② 選單**：從右邊滑出，寬 150 px，項目是播放中、資料庫、搜尋、裝置、設定。點左邊暗掉的區域就關閉。

**③ 資料庫**：頂部列左邊是選單、中間是標題、右邊是「回到正在播放」的音符。下面有三個分頁：歌單、喜歡的歌、最近播放。
- 清單每次載入 50 筆，捲到底再載下一頁。
- 縮圖用 Spotify 最小的那張圖（64 px），用 1/2 解碼成 32 px 再裁成 30 px。只有捲到畫面上的那幾列才去下載。
- 在「喜歡的歌」和「最近播放」裡點一首歌，會以 `uris` 陣列的方式播放：從點的那首開始，帶入目前已載入的後續曲目，最多 50 首。

**④ 歌單、專輯、歌手頁面**
- 頂部有「播放」和「隨機播放」按鈕。點一首歌會播放整個 context，從那首開始（`offset.uri`）；長按則加入待播。
- **歌單讀曲目回 404 或 403 時**：只顯示歌單資訊，以及「這個歌單只能整個播放」的提示和播放按鈕。
- **專輯頁面**：列出全部曲目。
- **歌手頁面**：Spotify 已經不提供熱門歌曲，所以頁面上是「播放」按鈕（播放 `spotify:artist:{id}` 這個 context）加上專輯和單曲清單，點了進入專輯頁。

**⑤ 搜尋鍵盤**：大千注音、英文 QWERTY 和 123 三種模式，詳細見 6.5。

**⑥ 搜尋結果**
- 一次請求拿回四種類型（各 10 筆）。四個分頁切換是在本機完成的，不會重新請求。
- 捲到底時，用 offset 再載入目前那一類的下一批 10 筆。
- 點歌曲：用 `uris` 直接播放。點歌手、專輯或歌單：進到 ④。
- 點頂部的搜尋框：回到鍵盤，保留原本打的字。

**⑦ 裝置**
- 列出 `GET /me/player/devices` 的結果。圖示依裝置類型顯示：手機、電腦、音響或電視。正在播放的那台用綠色並打勾；`is_restricted` 的裝置顯示成灰色，不能點。
- 點一台裝置，就把播放轉過去。
- 底部固定提示：「看不到你的手機？在手機上打開 Spotify 隨便播一首，再按右上角重新整理」。

**⑧ 設定**
- WiFi：打開螢幕上的 WiFi 選擇畫面（見 6.3 第 1 點）。
- 亮度：PWM 調光，存在 NVS。
- 觸控校正：四角校正，結果存在 NVS。第一次開機時也會自動跑一次。
- 登出：清除 token，回到登入引導畫面。
- 底部顯示版本和登入到期日。設定網址只在設定模式下顯示（見 6.3 第 9 點）。這一點跟 v3 草圖不同。

**共用行為**
- **錯誤用底部 toast 提示**（顯示 2–3 秒）：「沒有播放中的裝置」（404 `NO_ACTIVE_DEVICE`）、「這個操作需要 Premium」（403）、「Spotify 忙碌中，N 秒後再試」（429）。
- **斷線時**：頂部出現細橫幅「離線，重新連線中…」，並自動重連。
- **省電**：暫停而且 3 分鐘沒人碰，螢幕調暗到 10%；10 分鐘後關背光。被調暗時的第一次觸碰只會喚醒螢幕，不會觸發按鈕。正在播放時螢幕照設定的亮度維持常亮。

### 6.5 注音詞語輸入法

**鍵盤**（照 v3 ⑤）
- 第 1 到 4 排是大千排列的 41 個注音與聲調鍵；右側分別放退格、清除、取消。
- 第 5 排：中/英、123、一聲（空白鍵）、搜尋。

**音節組字**
- 每個音節有聲母、介音、韻母、聲調四個欄位。打到同一個欄位的鍵會**取代**原本的符號，跟電腦上的注音輸入法一樣。
- 按聲調鍵（ˊ ˇ ˋ ˙），或用空白鍵代表一聲，這個音節就完成，加入「待選緩衝區」。
- 待選緩衝區最多 8 個音節，以底線顯示在輸入框裡。
- 退格：先刪還沒完成的音節裡的符號，再刪緩衝區裡最後一個音節，最後刪已經上屏的字。

**候選列**（緩衝區不是空的時候）
- **排序**：
  1. 剛好吻合整個緩衝區的詞，依詞頻排序。
  2. 吻合緩衝區開頭幾個音節的詞，越長的越前面。
  3. 第一個音節的單字，依字頻排序。
- **上屏**：選了一個候選，就把那幾個字放到輸入框，並從緩衝區移除對應的音節，剩下的音節繼續選字。
- **翻頁**：候選列可以左右翻頁。

**聯想**（緩衝區是空的，而且剛上屏完一個字的時候）
- 候選列顯示詞庫裡以剛上屏的字開頭的詞，點了只補上後面的字。
- 開始打下一個注音時，聯想就消失。

**英文與數字模式**
- 英文是 QWERTY 排列，有 Shift 鍵。
- 123 模式有數字和常用符號。

**字典資料**
- **來源**：開源的注音資料，首選 McBopomofo 或 libtabe，因為授權寬鬆（MIT／BSD），可以嵌進韌體。libchewing 是 LGPL，非必要不用。**builder 要先確認授權。**
- **內容**：
  - 字表：字型涵蓋的每個字都附上讀音和字頻。
  - 詞庫：依詞頻挑前約 5 萬個 2 到 4 字的詞。
- **產生方式**：在 `tools/` 裡用 Python 腳本產生壓縮過的二進位資料，放進 flash 直接讀取（memory-mapped），**不複製到 RAM**。目標大小 ≤ 0.5 MB。

**輸入法引擎**
- 是純 C++ 邏輯，跟 LVGL 無關，所以可以在電腦上做單元測試（見 6.10）。

### 6.6 字型與分割區

- **中日文字型**：Noto Sans CJK（SIL OFL），用 `lv_font_conv` 轉成 16 px、2 bpp、壓縮格式。
  - 收錄範圍：整個 CJK 統一漢字區（U+4E00–U+9FFF，涵蓋繁體、簡體和日文漢字）、日文假名、注音和常用符號。**不收韓文**（使用者 2026-12-19 決定）。
  - 所有文字樣式都用它當後備字型。中日文字一律是 16 px，包括歌名。
- **英文字型**：Noto Sans，12、14、18 px 和 18 px 粗體。
- **圖示字型**：從 Material Symbols 挑約 30 個圖示，22 px 和 28 px 兩種大小。
- **缺字**：顯示成 □。
- **分割區**：自訂 `partitions.csv`，包含 nvs（24 KB）、phy_init 和一個約 3.8 MB 的 factory app。**沒有 OTA。**

### 6.7 網路、圖片與記憶體

- **TLS 連線**：同時只開一條 TLS 連線。對 `api.spotify.com` 盡量用 keep-alive 重複使用；`i.scdn.co`（圖片）和 `accounts.spotify.com` 用完就關。
- **憑證**：只放這三個網域需要的根 CA。用 Arduino 的 x509 憑證包或自己挑憑證都可以，由 builder 決定。
- **JSON**：用 ArduinoJson 7，搭配 filter，直接從 stream 解析。
- **封面圖片**：
  - 選 300 px 那張，用 TJpgDec 以 1/2 解碼成 150 px，再置中裁成 132 px，寫進開機時就配置好的 35 KB 緩衝。
  - 用串流方式解碼，不先把整張 JPEG 讀進 RAM。
  - 只在曲目換了的時候才下載。

### 6.8 輪詢

| 狀態 | `GET /me/player` 頻率 |
|---|---|
| 螢幕亮、正在播放 | 每 3 秒 |
| 螢幕亮、暫停 | 每 5 秒 |
| 螢幕調暗 | 每 15 秒 |
| 背光關閉 | 每 60 秒；一被觸碰就立刻同步一次 |

- **換歌時**：偵測到曲目 ID 改變，就去抓封面和愛心狀態。
- **遇到 429 時**：照 `Retry-After` 等待，最多等 30 秒，但 `QUOTA_EXCEEDED` 例外，要等滿 `Retry-After`。等待期間暫停輪詢，並顯示 toast。

### 6.9 NVS 儲存內容

- WiFi SSID 和密碼
- Client ID
- Refresh token
- 授權時間（用來算 180 天到期日）
- 觸控校正資料
- 亮度
- 螢幕變體（只在需要用執行期參數切換時才存）

### 6.10 測試與驗證

**開發環境（使用者已回答）**
- **CYD 目前沒有接在開發電腦上**（COM6 是別的裝置），所以開發時沒辦法自動燒錄。實機驗證要分批：每個里程碑結束時，給使用者一份精確的燒錄指令，以及要回報的序列輸出內容。如果使用者之後把 CYD 用 USB 接上這台電腦，就改由開發者直接燒錄、讀序列輸出。
- **可以用使用者的 Spotify 帳號測試真的 API**：
  - **登入工具**：`tools/spotify_login.py` 在電腦上跑 PKCE。它在 `127.0.0.1:8989/login` 監聽回呼，所以在電腦上可以自動接到。使用者在瀏覽器裡**自己登入**，開發者不碰密碼。
  - **token 存放**：存在 `.secrets/spotify_token.json`，這個資料夾要加進 `.gitignore`。
  - **用途**：
    1. 開發一開始，先逐一驗證 3.2 列出的 API 規則和 6.2 的端點，有不符的就改設計。
    2. 錄下真實回應當測試資料。提交前要把使用者 ID、名稱、私人歌單名稱換成假資料。
    3. 測試控制類 API 時，會短暫控制使用者正在用的裝置，**要先告知使用者**。
  - **Client ID**：使用者需要在 Spotify for Developers 建一個 App，並註冊 Redirect URI `http://127.0.0.1:8989/login`。步驟寫在 README，第一次要用時再請使用者提供 Client ID。

- **電腦上的單元測試**：用 PlatformIO 的 `native` 環境加 Unity，測下列項目：
  - PKCE：用 RFC 7636 的測試向量驗證。
  - 回呼網址解析：包含缺少 code、state 不符、URL 編碼等情況。
  - JSON 轉成 models：用錄下來的 Spotify 回應當測試資料，包括 204、episode、`null` 欄位、超長字串、CJK 字串。
  - 進度推算。
  - 重複模式的切換順序。
  - 429、401、5xx 的退避與重試邏輯。
  - 輸入法引擎：音節組字、取代規則、候選排序、詞語吻合、聯想、退格。
- **建置檢查**：兩個環境都要能 `pio run` 成功。大小報告必須放得進分割區，heap 最低值要寫進記錄。
- **實機驗收清單**：由使用者燒錄並照著做。
  1. 第一次設定。
  2. 登入。
  3. 8 個畫面的每個操作。
  4. 用注音打「周杰倫」並播放。
  5. 拔掉 WiFi 再接回。
  6. 弄壞 refresh token，確認會出現重新登入畫面。
  7. 連續操作 30 分鐘，確認不當機、heap 沒有一直下降。

### 6.11 建置與燒錄（我的決定）

- 使用者的電腦上已經裝好 PlatformIO，所以用 PlatformIO 編譯，再透過 USB 燒錄（`pio run -e <env> -t upload`）。不另外做網頁燒錄工具。
- 產生好的字型和字典檔案**直接提交進 repo**。這樣只要有 PlatformIO 就能編譯，不必另外裝 Node（`lv_font_conv`）或 Python。`tools/` 裡保留產生用的腳本，方便以後重新產生。
- README 要寫清楚：怎麼分辨自己的板子是哪個版本、該用哪個環境，以及一行燒錄指令。

### 6.12 交給 builder 決定的事

- 各套件的確切版本；`ui/` 的程式結構和檔案切法。
- 字典資料的來源和格式（前提是授權允許嵌入）。
- `lv_font_conv` 的參數、確切的字集清單。
- 縮圖快取的大小、確切的輪詢間隔（不偏離 6.8 太多即可）。
- 根 CA 的放法、分割區的確切位址。
- 封面要不要改用 150 px 不裁切，讓版面微調一下（必須維持 v3 的整體配置）。
- 「喜歡的歌」能不能用 `spotify:user:{id}:collection` 當 context 播放。可以的話就優先用它；不行就維持 6.4 寫的 `uris` 做法。
- **螢幕變體**：用兩個 PlatformIO 環境 `cyd`（ILI9341）和 `cyd2usb`（ST7789 + 反色），README 要教使用者怎麼分辨自己的板子。

### 6.13 風險與對策

| 風險 | 對策 |
|---|---|
| 沒有 PSRAM，heap 不夠 | 第一個里程碑先做「TLS + LVGL + 封面解碼」的最小原型並量 heap，不夠就調 WiFi 緩衝區和 LVGL 記憶體池 |
| Flash 放不下 | 字型和詞庫產生後立刻量大小，照 3.3 的刪減順序處理 |
| Spotify API 又改 | 端點集中在 `spotify_api`，錯誤訊息要具體 |
| 手機從裝置清單消失 | 在 ①⑦ 用文字引導；這是 Spotify 的行為，無法解決 |
| 180 天要重新登入 | 提前提醒，並提供 QR code 讓使用者一路跟著做 |
| 電阻觸控不準 | 第一次開機強制校正；按鍵最小 27×30 px，主要按鈕 ≥ 36 px |
