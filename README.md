# CYD Spotify 遙控器

在 ESP32-2432S028R（CYD）上遙控 Spotify 的觸控螢幕遙控器，功能移植自 [spotifast](https://github.com/crmne/spotifast)。

- 設計：[docs/superpowers/specs/2026-12-19-cyd-spotify-remote-design.md](docs/superpowers/specs/2026-12-19-cyd-spotify-remote-design.md)
- 計畫：[docs/superpowers/plans/2026-12-19-cyd-spotify-remote.md](docs/superpowers/plans/2026-12-19-cyd-spotify-remote.md)

## 建立 Spotify App（只需要做一次）

需要 Spotify Premium 帳號。

1. 打開 <https://developer.spotify.com/dashboard>，登入後按 **Create app**。
2. App name 和 Description 隨便填。
3. **Redirect URIs** 填入 `http://127.0.0.1:8989/login`，按 Add。
4. API 勾選 **Web API**，同意條款後按 Save。
5. 在 App 的 Settings 複製 **Client ID**。

開發工具會用到這個 Client ID：存到 `.secrets/client_id.txt`（這個資料夾不會進 git）。

## 開發

- 編譯與燒錄請在 PowerShell 或 cmd 執行，不要用 Git Bash（ESP-IDF 不支援 MSYS）：
  `pio run -e cyd2usb -t upload`
- 電腦上的單元測試：`powershell -ExecutionPolicy Bypass -File tools/test.ps1`
- 看序列輸出：`python tools/serial_log.py COM9 30`
- 在電腦上登入 Spotify（給開發工具用）：`python tools/spotify_login.py`
- 錄製 API 回應當測試資料：`python tools/record_fixtures.py --verify`
