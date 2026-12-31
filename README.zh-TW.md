[English](README.md) · [简体中文](README.zh-CN.md) · **繁體中文** · [日本語](README.ja.md) · [한국어](README.ko.md) · [Español](README.es.md) · [Français](README.fr.md) · [Deutsch](README.de.md) · [Português (Brasil)](README.pt-BR.md)

![BabyBox · 一起認字，動手做實驗](docs/assets/cover.png)

[安裝](docs/INSTALL.zh-CN.md) · [親子活動](docs/LEARN.zh-CN.md) · [語音](tools/VOICES.zh-CN.md) · [AI 與辨識](tools/studio/PROVIDERS_CN.md) · [隱私](docs/PRIVACY.zh-CN.md) · [韌體](docs/BUILD.zh-CN.md)

# BabyBox

**把 ESP-Mosaico 變成全家一起玩的學習盒。** 點一下小書，聽聽「鱼」怎麼唸，再去繪本裡找一條魚。往右滑進實驗室，把小球放在斜坡上，猜猜它能不能撞響鈴鐺。

入門認字、科學實驗和錄音回放都能離線使用。家長可以在電腦或 NAS 上架設 **BabyBox Studio**，挑選照片、影片、音樂和留言，也能查看學習進度。無須註冊雲端帳號或付費購買語音服務。

本頁使用繁體中文。裝置、工作台和字卡仍顯示簡體中文，示範發音為普通話。下方保留實際選單名稱，詳細指南提供簡體中文及英文。

## 選擇安裝方式

[下載通用韌體與校驗檔](https://github.com/jonathanoccupied/BabyBox/releases/latest) · [下載 Studio 原始碼（ZIP）](https://github.com/jonathanoccupied/BabyBox/archive/refs/heads/main.zip)

| 用途 | 做法 |
| --- | --- |
| [裝置單機版](docs/DEVICE.zh-CN.md) | 先備份，核對校驗值，再透過 USB 安裝 `BabyBox-2.0.0.irisfw`。請勿抹除整片快閃記憶體。 |
| 創作社群（審核通過後） | 進入 Vibe Mode，在 **Settings → Wi-Fi** 連上無線網路，選 **Download**，輸入六位數編號，核對名稱並下載，再選 **Run**。 |
| [Studio · Docker](docs/INSTALL.zh-CN.md) | 建議使用 Python 3.12 與 Docker Compose 2.20 以上版本。解壓縮原始碼，啟動 Docker，執行 `python3 babybox.py`。Windows 也可按兩下 `Start.cmd`，macOS 可執行 `./Start.command`。 |
| Studio · 免 Docker 試用 | 在 macOS 或 Linux 安裝 Python 3.12、OpenSSL、FFmpeg（含 ffprobe），執行下方指令。僅限本機，無法配對。按 `Ctrl+C` 停止。 |
| [Studio Lite · Cloudflare](docs/CLOUDFLARE.zh-CN.md) | 使用下方按鈕部署公開網頁。練習紀錄和媒體只儲存在目前的瀏覽器，無法配對、轉碼或使用 AI。 |
| [家庭同步](docs/BUILD.zh-CN.md) | 將 `LAN_IP` 換成主機的區域網路 IPv4 位址，以 Docker 執行 `python3 babybox.py --lan LAN_IP`。建置並安裝家用配對韌體，連上 Wi-Fi，再透過 USB 配對。 |

[![將 Studio Lite 部署到 Cloudflare](https://deploy.workers.cloudflare.com/button)](https://deploy.workers.cloudflare.com/?url=https://github.com/jonathanoccupied/BabyBox)

**免 Docker 試用**　解壓縮原始碼，在 `babybox.py` 所在的資料夾執行以下指令。

```bash
python3 -m venv .venv
source .venv/bin/activate
python3 -m pip install -r tools/studio/requirements-local.txt
python3 babybox.py --local
```

用 Docker 或本機模式試用時，在同一台電腦開啟 [Studio](https://127.0.0.1:8845)。核對 [TLS 憑證指紋](docs/INSTALL.zh-CN.md)，以 `parent` 和終端機提示的密碼檔內容登入。

## 孩子在學習盒上能做什麼

<img src="docs/assets/device.png" width="24%" alt="裝置首頁"> <img src="docs/assets/reading.png" width="24%" alt="聽音找魚"> <img src="docs/assets/ramp.png" width="24%" alt="斜坡挑戰"> <img src="docs/assets/pond.png" width="24%" alt="浮沉實驗">

- **認字與實驗。** 點小書，聽讀音，從兩個字中選出答案，再看筆順。每回合三題，內建 9 個字。配對 Studio 後可學 3,000 個單字和 635 個詞句。點燒瓶或從首頁往右滑，就能進入實驗室，探索小球、水、平衡、光影和工程。全部 135 關都能離線玩。
- **錄音留言。** 進入錄音頁後，要親手點一下中央的麥克風才會開始錄音。每則最長 20 秒，從首頁往左滑即可回聽。
- **看影片、翻相簿、聽音樂。** 從四格縮圖選一部影片，全螢幕播放時點中央即可暫停。上下滑動可切換照片，翻相簿時還能在背景播放音樂。單機版沒有預載家庭影片與曲庫，從 Studio 同步並快取到裝置的素材可離線播放。
- **語音操作。** 在首頁點一下小熊「小特」。使用 `main` 原始碼編譯的韌體時，也可以用國語說「小特小特」（Xiǎotè Xiǎotè）或「你好小特」（Nǐ hǎo Xiǎotè）。語音喚醒僅限首頁。等小特回應後，就能用「暂停」（暫停）、「回家」（回首頁）等內建的固定口令。認字和實驗室則用觸控操作進入。

**AI 對話可自行選用。** 需先配對 Studio，設定語音辨識和支援工具呼叫的語言模型。試著說「打开相册」（開啟相簿），也能按名稱或主題點播已上架的素材、調整音量，或問個簡短的問題。同一段對話中，上次回覆後的 90 秒內，Studio 最多可參考最近 3 輪問答。這個時限只適用於沿用對話脈絡，並不保證資料會在時限後刪除。

明確說出「记住我最喜欢蓝色」（記住我最喜歡藍色）這類要求後，系統可按裝置分別記住顏色、動物、食物、音樂和興趣等偏好，每一類各一項。也能請它忘記指定偏好。請勿輸入姓名、住址等身分資料。

**原始碼版的省電設定**　按橙色 AI 鍵可調整螢幕自動關閉的時間，預設為 1 分鐘。輕觸即可喚醒。使用電池時，螢幕關閉後再閒置約 10 分鐘會自動關機。螢幕關閉時音樂仍會繼續播放。

## 家長在 BabyBox Studio 能做什麼

- **整理素材。** 拖入多個檔案，確認上傳後自動逐一轉換成裝置可播放的格式。可以用別名搜尋，保留原始影片並將選取的片段另存新檔，也能預覽照片在裝置上顯示的正方形範圍。
- **管理留言與點播。** 在瀏覽器錄製最長 60 秒的留言，試聽後再上傳。從裝置備份的留言預設暫停點播。素材上架或下架，要等配對裝置下次成功同步才會生效。
- **掌握學習與服務狀態。** 查看近 7 天的練習天數、首次答對與提示後認出的次數，以及待複習的字詞。開啟 **使用指南**，還能查看配對狀態和語音辨識、對話與朗讀設定。

[功能與使用條件](docs/FEATURES.zh-CN.md) · [親子活動指南](docs/LEARN.zh-CN.md)

## 使用 Docker 試用 Studio

安裝 Python 3.10 以上版本和含 Compose v2.20 以上版本的 Docker。啟動 Docker，在 `babybox.py` 所在的資料夾執行以下指令。初次建置會連網下載相依套件。

```sh
python3 babybox.py
```

Windows 可在 PowerShell 執行 `py babybox.py` 或按兩下 `Start.cmd`。macOS 也可執行 `./Start.command`。

1. 在同一台電腦開啟 [https://127.0.0.1:8845](https://127.0.0.1:8845)。先比對瀏覽器中的自簽憑證指紋與終端機的輸出，再以 `parent` 和啟動程式指定檔案內的密碼登入。
2. 開啟 **识字进度**，到 **看图启蒙** 找找「鱼、山、小」。尚未配對也能瀏覽字表。
3. 回到 **素材库**，選取 **添加素材**，試著上傳一張自己的畫。試用與區域網路模式的媒體庫彼此獨立。新媒體庫是空的，下圖使用示範資料。

![Studio 示範媒體庫中的影片、音樂、圖片與留言](docs/assets/studio.png)

## 連接家裡的學習盒

把 `LAN_IP` 換成執行 Studio 的電腦或 NAS 在區域網路中的 IPv4 位址。第一次執行需要下載語音模型。

```sh
python3 babybox.py --lan LAN_IP --offline-voice
```

這會啟用本機的 Vosk 和 Piper。AI 對話需另外開啟。通用韌體可單機使用。若要同步，請依[安裝指南](docs/INSTALL.zh-CN.md)及[韌體指南](docs/BUILD.zh-CN.md)建置自己的配對版，設定 Wi-Fi 並完成配對。服務僅限可信任的區域網路，請勿將連接埠開放至網際網路。

## 選擇語音與對話服務

裝置會播放內建的普通話提示。Studio 預設用本機 **eSpeak NG** 唸出動態回覆，有柔和、明快和沉穩三種設定，也可以改用 **Piper**。語音辨識可選 **Vosk**，對話可搭配本機 **Ollama**、DeepSeek、OpenAI、通義千問或相容服務。豆包語音為選用功能。

雲端服務可能接收音訊或文字，也可能收費。啟用前請閱讀[隱私說明](docs/PRIVACY.zh-CN.md)、[語音指南](tools/VOICES.zh-CN.md)及[服務設定](tools/studio/PROVIDERS_CN.md)。

## 一起改進 BabyBox

歡迎協助修正讀音、設計親子實驗或改善安裝流程。請附版本、操作步驟、預期及實際結果。使用虛構範例，避免揭露兒童資料、裝置識別碼、住址或金鑰。詳見[課程來源](tools/studio/LESSONS.zh-CN.md)。

[裝置程式碼](components/app_hello/) · [Studio 程式碼](tools/studio/) · [參與貢獻](CONTRIBUTING.md) · [版本紀錄](CHANGELOG.md) · [安全回報](SECURITY.md) · [授權與致謝](THIRD_PARTY.zh-CN.md)
