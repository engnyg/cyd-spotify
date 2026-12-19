# CYD Spotify 遙控器

在 ESP32-2432S028R（CYD，2.8 吋觸控螢幕）上遙控 Spotify。功能移植自 [spotifast](https://github.com/crmne/spotifast) 的遙控部分：顯示正在播放、切歌、調音量、瀏覽資料庫、用**注音**搜尋、切換播放裝置。聲音由手機或電腦播放（藍牙音響照常連手機），CYD 本身不出聲。

- 設計：[docs/superpowers/specs/2026-12-19-cyd-spotify-remote-design.md](docs/superpowers/specs/2026-12-19-cyd-spotify-remote-design.md)
- 計畫：[docs/superpowers/plans/2026-12-19-cyd-spotify-remote.md](docs/superpowers/plans/2026-12-19-cyd-spotify-remote.md)
- 驗收清單：[docs/acceptance.md](docs/acceptance.md)

## 需要的東西

- ESP32-2432S028R。雙 USB 孔（USB-C + micro-USB）和只有 micro-USB 的版本都可以。
- Spotify **Premium** 帳號。Spotify 只開放 Premium 帳號用 API 遙控播放。
- 一個 2.4 GHz 的 WiFi。ESP32 不支援 5 GHz。

## 燒錄

裝好 [PlatformIO](https://platformio.org/)。請在 **PowerShell 或 cmd** 執行指令，不要用 Git Bash，因為 ESP-IDF 不支援 MSYS：

```
pio run -e cyd2usb -t upload
```

- 兩種板子目前都用 `cyd2usb`，實測是 ILI9341、不開反相、BGR 色序。
- 如果顏色不對，到 `platformio.ini` 調整 `CYD_INVERT` 和 `CYD_BGR`。
- 如果畫面上下顛倒，把 `-DCYD_MADCTL_ROT=0xE0` 加到 build_flags。

## 第一次使用

1. **觸控校正**：依序點四個白色十字的中心，每次按住約半秒。
   - 之後想重新校正：開機時按住螢幕，或到「設定 → 觸控校正」。
   - 如果螢幕有一角的觸控損壞，校正會自動用另外三個角推算。
2. **選 WiFi**：從清單點你的網路，用螢幕鍵盤輸入密碼，按「連線」。
3. **建立 Spotify App**（只需要做一次）：
   1. 打開 <https://developer.spotify.com/dashboard>，按 **Create app**。
   2. **Redirect URI** 填 `http://127.0.0.1:8989/login`，按新增。
   3. API 勾選 **Web API**，同意條款後儲存。
   4. 複製 **Client ID**。
4. **登入**：CYD 會顯示一個網址和 QR code。用連在同一個 WiFi 的手機或電腦打開它：
   1. 貼上 Client ID，按儲存。
   2. 按「登入 Spotify」，在新分頁登入並同意。
   3. 新分頁會跳到「無法連線」，這是正常的。把網址列整串複製下來，貼回 CYD 的網頁，按「完成登入」。
   4. 網頁顯示「正在完成登入…」之後就會連不上，這也是正常的：CYD 會關掉網頁伺服器去完成登入，接著自動切到播放畫面。

## 操作

- **正在播放**：
  - 可以播放/暫停、上一首/下一首、拖曳進度條、調音量、按愛心、切換隨機播放和重複播放。
  - 點裝置名稱可以切換播放裝置。
- **選單**：點右上角的 ☰，可以切換到資料庫、搜尋、裝置、設定。
- **資料庫**：
  - 有歌單、喜歡的歌、最近播放三個分頁。
  - 點歌單可以看裡面的歌；點一首歌就從那首開始播；**長按**歌曲會加入待播清單。
- **搜尋**：
  - 鍵盤是大千注音，可以連續打幾個音再選詞，也有聯想字。
  - 「中/英」切換到英文鍵盤，「123」切換到數字。
  - 結果分成歌曲、歌手、專輯、歌單。
- **省電**：暫停而且 3 分鐘沒碰，螢幕會調暗；10 分鐘後關閉背光。碰一下會亮回來，這一下不會按到任何按鈕。

## 已知限制

- **手機必須正在播放或剛播過**，Spotify 才會把它列為可遙控的裝置。看不到手機時，在手機上隨便播一首，再到「裝置」頁按重新整理。
- **每 180 天要重新登入一次**，這是 Spotify 的規定。到期前 14 天，播放畫面右上角會出現提醒圖示。
- **Spotify 官方歌單只能整個播放**，例如 Daily Mix。Spotify 不讓開發者 App 讀這類歌單的曲目。
- **歌手頁面沒有「熱門歌曲」**，因為 Spotify 已經移除這個 API。歌手頁會改成列出專輯和單曲。
- **封面圖片走一般 HTTP**：為了省下 TLS 用的記憶體，同一網路上的人可能看到你載入了哪張封面。登入和所有 API 請求仍然全程加密。
- **只能用 USB 更新韌體**：字型和注音字典佔掉 Flash，沒有空間做無線更新。
- **字型範圍**：繁體、簡體、日文都可以顯示，不收韓文；極少見的字會顯示成 □。

## 開發

- 電腦上的單元測試：`powershell -ExecutionPolicy Bypass -File tools/test.ps1`
- 開發版韌體多了序列埠指令（`help` 列出指令）：`pio run -e cyd2usb_dev -t upload`
- 看序列輸出：`python tools/serial_log.py COM9 30`
- 在電腦上登入 Spotify（給開發工具用）：`python tools/spotify_login.py`，Client ID 放在 `.secrets/client_id.txt`。
- 錄製 API 回應當測試資料：`python tools/record_fixtures.py --verify`
- 重新產生字型：`python -I tools/gen_fonts.py`（需要 Node）
- 重新產生注音字典：`python -I tools/build_dict.py --mcbopomofo .downloads/mcbopomofo/Source/Data`

第三方資料的授權見 [assets/LICENSES.md](assets/LICENSES.md)：小麥注音字典（MIT）、思源黑體（SIL OFL）、Material Icons（Apache-2.0）、TJpgDec。
