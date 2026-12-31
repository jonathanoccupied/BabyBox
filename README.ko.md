[English](README.md) · [简体中文](README.zh-CN.md) · [繁體中文](README.zh-TW.md) · [日本語](README.ja.md) · **한국어** · [Español](README.es.md) · [Français](README.fr.md) · [Deutsch](README.de.md) · [Português (Brasil)](README.pt-BR.md)

![BabyBox와 함께 가족이 중국어 한자를 익히고 과학 실험을 하는 시간](docs/assets/cover-global.png)

[설치](docs/INSTALL.md) · [가족 활동](docs/LEARN.md) · [음성](tools/VOICES.md) · [AI와 음성 인식](tools/studio/PROVIDERS.md) · [개인정보 보호](docs/PRIVACY.md) · [펌웨어](docs/BUILD.md)

# BabyBox

**ESP-Mosaico를 온 가족이 함께 배우고 노는 작은 학습 상자로 바꿔 보세요.** 책 아이콘을 눌러 ‘鱼’(*yú*, 물고기)의 발음을 듣고 그림책에서도 물고기를 찾아보세요. 화면을 오른쪽으로 쓸어 실험실에 들어가면 경사로에 공을 올려놓을 수 있어요. 공을 굴리면 종이 울릴까요?

첫 한자 수업부터 모든 과학 실험, 녹음과 다시 듣기까지 오프라인으로 즐길 수 있습니다. 보호자는 집에 있는 컴퓨터나 NAS에서 **BabyBox Studio**를 실행해 사진, 동영상, 음악, 음성 메시지를 고르고 아이의 학습 진도를 확인할 수 있습니다. **클라우드 계정이나 유료 음성 서비스가 없어도 됩니다.**

한국어로 제공하는 부분은 이 저장소의 안내 문서입니다. 기기와 Studio의 화면은 중국어로 표시되고, 수업과 음성 안내에는 표준 중국어(보통화)를 사용합니다. 아래에서는 화면에 표시되는 중국어 메뉴 이름에 한국어 뜻을 덧붙였습니다. 링크된 상세 안내는 영어로 제공됩니다.

## 설치 방법 선택하기

[오프라인 펌웨어 및 체크섬 다운로드](https://github.com/jonathanoccupied/BabyBox/releases/latest) · [Studio 소스 다운로드(ZIP)](https://github.com/jonathanoccupied/BabyBox/archive/refs/heads/main.zip)

| 목적 | 방법 |
| --- | --- |
| [기기만 사용하기](docs/DEVICE.md) | 먼저 백업하고 체크섬을 확인한 다음 USB로 `BabyBox-2.0.0.irisfw`를 설치하세요. 플래시 메모리 전체를 지우지 마세요. |
| 커뮤니티에서 설치하기(심사 통과 후) | Vibe Mode에서 **Settings → Wi-Fi**로 네트워크에 연결하고 **Download**에서 여섯 자리 번호를 입력하세요. 이름을 확인해 다운로드한 뒤 **Run**을 선택하세요. |
| [Studio · Docker](docs/INSTALL.md) | Python 3.12와 Docker Compose 2.20 이상을 권장합니다. 소스 압축을 풀고 Docker를 시작한 뒤 `python3 babybox.py`를 실행하세요. Windows에서는 `Start.cmd`, macOS에서는 `./Start.command`도 사용할 수 있습니다. |
| Studio · Docker 없이 체험하기 | macOS 또는 Linux에 Python 3.12, OpenSSL, FFmpeg(ffprobe 포함)를 설치하고 아래 명령을 실행하세요. 이 컴퓨터에서만 열 수 있고 기기 페어링은 지원하지 않습니다. `Ctrl+C`로 종료하세요. |
| [Studio Lite · Cloudflare](docs/CLOUDFLARE.md) | 아래 버튼으로 공개 웹페이지를 배포하세요. 연습 기록과 미디어는 사용 중인 브라우저에만 저장됩니다. 기기 페어링, 미디어 변환, AI는 지원하지 않습니다. |
| [가정 내 동기화](docs/BUILD.md) | `LAN_IP`를 호스트의 사설 IPv4 주소로 바꾸고 Docker에서 `python3 babybox.py --lan LAN_IP`를 실행하세요. 집에서 쓸 전용 펌웨어를 빌드해 설치한 뒤 Wi-Fi를 연결하고 USB로 페어링하세요. |

[![Cloudflare에 Studio Lite 배포하기](https://deploy.workers.cloudflare.com/button)](https://deploy.workers.cloudflare.com/?url=https://github.com/jonathanoccupied/BabyBox)

**Docker 없이 체험하려면** 압축을 푼 소스에서 `babybox.py`가 있는 폴더로 이동해 아래 명령을 실행하세요.

```bash
python3 -m venv .venv
source .venv/bin/activate
python3 -m pip install -r tools/studio/requirements-local.txt
python3 babybox.py --local
```

Docker 데모와 로컬 데모는 같은 컴퓨터에서 [Studio](https://127.0.0.1:8845)를 여세요. [TLS 인증서 지문을 확인](docs/INSTALL.md)하고 `parent` 계정과 터미널에 안내된 파일 속 암호로 로그인하세요.

## 기기에서 할 수 있는 일

<img src="docs/assets/device.png" width="24%" alt="홈 화면"> <img src="docs/assets/reading.png" width="24%" alt="물고기 한자 찾기"> <img src="docs/assets/ramp.png" width="24%" alt="경사로 실험"> <img src="docs/assets/pond.png" width="24%" alt="뜨는 것과 가라앉는 것">

- **한자와 과학.** 책을 눌러 발음을 듣고 두 글자 중 하나를 고른 뒤 획순을 살펴보세요. 한 번에 세 문제씩 풀며 기기에 9자가 들어 있습니다. Studio와 페어링하면 한자 3,000자와 단어 및 표현 635개를 배울 수 있습니다. 플라스크를 누르거나 홈 화면을 오른쪽으로 쓸면 실험실이 열립니다. 공, 물, 균형, 빛, 공학을 주제로 한 135개 단계를 모두 오프라인에서 즐길 수 있습니다.
- **음성 메시지.** 녹음 화면에서 중앙의 마이크를 직접 눌러야 녹음이 시작됩니다. 한 번에 최대 20초까지 녹음할 수 있고 홈 화면을 왼쪽으로 쓸면 다시 들을 수 있습니다.
- **동영상, 사진, 음악.** 미리 보기 네 개 중 하나를 눌러 동영상을 전체 화면으로 재생하고 화면 중앙을 누르면 일시 정지됩니다. 사진은 위아래로 쓸어 넘기며 음악을 계속 들을 수 있습니다. 배포용 펌웨어에는 가족의 동영상과 음악이 들어 있지 않습니다. Studio에서 받아 기기에 캐시한 자료는 오프라인에서도 재생할 수 있습니다.
- **음성 명령.** 홈 화면에서 곰 캐릭터 샤오터(小特)를 누르세요. `main`에서 빌드한 펌웨어에서는 홈 화면에서만 표준 중국어로 “小特小特”(Xiǎotè Xiǎotè) 또는 “你好小特”(Nǐ hǎo Xiǎotè)라고 불러 깨울 수도 있습니다. 샤오터가 인사한 뒤에 말씀하세요. 기기만으로도 “暂停”(일시 정지), “回家”(홈으로 돌아가기) 같은 정해진 중국어 명령을 쓸 수 있습니다. 한자 학습과 실험실은 화면을 터치해 엽니다.

**AI 대화는 선택 사항입니다.** Studio와 페어링하고 음성 인식과 도구 호출을 지원하는 언어 모델을 설정해야 합니다. “打开相册”(앨범 열어 줘)처럼 미디어 화면을 열거나 이미 등록한 자료를 이름이나 주제로 찾아 재생할 수 있습니다. 음량을 바꾸거나 짧은 질문을 할 수도 있습니다. 같은 대화에서 마지막 응답 후 90초 이내에는 최근 세 번의 문답까지 참고할 수 있습니다. 이 시간은 데이터 삭제 기한을 뜻하지 않습니다.

“记住我最喜欢蓝色”(내가 파란색을 제일 좋아한다는 걸 기억해 줘)처럼 명확히 부탁하면 기기별로 좋아하는 색, 동물, 음식, 음악, 관심사를 하나씩 저장할 수 있습니다. 잊어 달라고 요청하면 지울 수도 있습니다. 이름이나 주소처럼 신원을 알 수 있는 정보는 입력하지 마세요.

**소스 빌드의 절전 설정**　주황색 AI 버튼으로 화면이 꺼지는 시간을 설정하세요. 기본값은 1분이며 화면을 한 번 탭하면 다시 켜집니다. 배터리로 작동할 때 화면이 꺼진 뒤 약 10분간 더 사용하지 않으면 전원이 꺼집니다. 화면이 꺼져도 음악은 계속 재생됩니다.

## 보호자를 위한 BabyBox Studio

- **자료 준비.** 여러 파일을 끌어다 놓고 업로드하면 기기에 맞게 차례로 변환합니다. 별칭으로도 자료를 찾을 수 있고 원본을 그대로 두고 동영상에서 원하는 구간만 따로 저장할 수 있습니다. 사진은 기기에 표시될 정사각형 영역을 미리 볼 수 있습니다.
- **메시지와 재생 권한.** 브라우저에서 최대 60초까지 녹음하고 들어 본 뒤 올릴 수 있습니다. 기기에서 백업한 메시지는 기본적으로 Studio를 통한 재생이 꺼져 있습니다. 자료의 재생 허용이나 중지 설정은 페어링한 기기가 다음 동기화에 성공할 때 반영됩니다.
- **학습과 연결 상태.** 최근 7일간의 연습 일수, 첫 시도에 맞힌 횟수, 힌트를 보고 맞힌 횟수와 복습할 글자를 확인하세요. **使用指南**(사용 안내)에서는 페어링 상태와 음성 인식, 채팅, 음성 합성 설정을 확인할 수 있습니다.

[기능과 이용 조건](docs/FEATURES.md) · [가족 활동 안내](docs/LEARN.md)

## Docker로 Studio 체험하기

Python 3.10 이상과 Docker(Compose v2.20 이상)를 설치하세요. Docker를 시작한 뒤 `babybox.py`가 있는 폴더에서 다음 명령을 실행하세요. 처음 빌드할 때 필요한 파일을 내려받으므로 인터넷 연결이 필요합니다.

```sh
python3 babybox.py
```

Windows에서는 PowerShell에서 `py babybox.py`를 실행하세요. Windows에서 `Start.cmd`를 두 번 클릭하거나 macOS에서 `./Start.command`를 실행해도 됩니다.

1. 같은 컴퓨터에서 [https://127.0.0.1:8845](https://127.0.0.1:8845)를 여세요. 브라우저에 표시된 자체 서명 인증서의 SHA-256 지문이 터미널의 지문과 일치할 때만 연결을 허용하세요. 사용자 이름은 `parent`이고 비밀번호는 실행 시 터미널에 경로가 표시되는 `password.txt` 파일에 있습니다.
2. **识字进度**(한자 학습 진도)를 열고 **看图启蒙**(그림으로 배우는 첫 한자)에서 ‘鱼’, ‘山’, ‘小’를 찾아보세요. 기기를 연결하기 전에도 한자 목록을 살펴볼 수 있습니다.
3. **素材库**(자료실)로 돌아가 **添加素材**(자료 추가)를 누르고 직접 그린 그림을 올려 보세요. 체험용 자료실과 가정용 네트워크의 자료실은 서로 분리되어 있고 처음에는 모두 비어 있습니다. 아래 화면은 예시 데이터를 사용했습니다.

![BabyBox Studio 자료실에 표시된 동영상, 음악, 사진과 일시 정지된 음성 메시지](docs/assets/studio.png)

## 집에서 기기 연결하기

아래 명령에서 `LAN_IP`를 **Studio가 실행되는 컴퓨터나 NAS**의 사설 IPv4 주소로 바꾸세요. 오프라인 음성 모델은 처음에 한 번 내려받습니다.

```sh
python3 babybox.py --lan LAN_IP --offline-voice
```

이 명령은 Studio를 시작하고 Vosk와 Piper를 로컬에서 실행하도록 설정합니다. AI 채팅은 별도로 설정해야 합니다. 공개 펌웨어에는 가정별 접속 정보가 없습니다. 동기화하려면 집에서 쓰는 Studio에 맞춰 펌웨어를 직접 빌드하고 기기에 설치한 뒤 Wi-Fi를 설정하고 Studio와 페어링하세요.

인증서와 계정은 [설치 안내](docs/INSTALL.md), 기기 설정은 [펌웨어 안내](docs/BUILD.md)를 참고하세요. 기기용 포트 8844와 보호자용 포트 8845는 신뢰할 수 있는 내부 네트워크에서만 사용하고 인터넷에 공개하지 마세요.

## 음성과 대화 방식 선택하기

기기에는 표준 중국어 음성 안내가 들어 있습니다. Studio는 기본적으로 **eSpeak NG**를 사용해 답변을 로컬에서 읽어 줍니다. 부드럽게, 밝게, 차분하게 세 가지 설정 중 하나를 선택하거나 로컬 음성 합성 엔진인 **Piper**로 바꿀 수 있습니다.

대화 기능은 **Vosk** 음성 인식과 **Ollama**의 로컬 모델을 조합해 사용할 수 있습니다. DeepSeek, OpenAI, Qwen 또는 호환 서비스도 지원합니다. Doubao 음성 인식과 음성 합성은 선택 사항입니다.

클라우드 서비스를 켜면 음성이나 텍스트가 외부로 전송되고 요금이 부과될 수 있습니다. 먼저 [개인정보 보호](docs/PRIVACY.md), [음성 옵션](tools/VOICES.md), [서비스 설정](tools/studio/PROVIDERS.md)을 확인하세요.

## BabyBox에 기여하기

발음 교정, 새로운 가족 활동, 더 쉬운 설치 방법에 대한 제안을 환영합니다. 오류를 제보할 때는 버전과 재현 절차, 기대한 동작과 실제 결과를 적어 주세요. 예시에는 가상 데이터를 사용하고 아동의 개인정보, 기기 식별자, 주소, 인증 정보는 공개하지 마세요. 자료 출처와 개별 라이선스는 [교육 과정 안내](tools/studio/LESSONS.md)에서 확인할 수 있습니다.

[기기 화면과 조작 코드](components/app_hello/) · [Studio 소스 코드](tools/studio/) · [빌드 및 테스트](docs/BUILD.md)

[기여 방법](CONTRIBUTING.md) · [변경 기록](CHANGELOG.md) · [보안](SECURITY.md) · [라이선스 및 감사의 글](THIRD_PARTY.md)
