[English](README.md) · [简体中文](README.zh-CN.md) · [繁體中文](README.zh-TW.md) · [日本語](README.ja.md) · [한국어](README.ko.md) · [Español](README.es.md) · [Français](README.fr.md) · [Deutsch](README.de.md) · **Português (Brasil)**

![BabyBox para ESP-Mosaico com o ursinho e a ficha do peixe](docs/assets/cover-global.png)

[Instalação](docs/INSTALL.md) · [Atividades](docs/LEARN.md) · [Vozes](tools/VOICES.md) · [IA e fala](tools/studio/PROVIDERS.md) · [Privacidade](docs/PRIVACY.md) · [Firmware](docs/BUILD.md)

# BabyBox

**Use o ESP-Mosaico para explorar o mandarim e a ciência em família.** Toque no livro para ouvir 鱼 (*yú*, peixe) e procure um peixe em um livro ilustrado. Deslize a tela para a direita para entrar no laboratório e coloque uma bolinha na rampa. Será que ela vai tocar o sino?

O dispositivo e o **BabyBox Studio** exibem os menus em chinês simplificado. As gravações e os comandos de voz são em mandarim. Para começar a aprender e fazer experimentos, não é preciso criar uma conta na nuvem nem pagar por um serviço de voz.

## Escolha como instalar o BabyBox

[Baixar o firmware para uso offline e os arquivos de verificação](https://github.com/jonathanoccupied/BabyBox/releases/latest) · [Baixar o código do Studio (ZIP)](https://github.com/jonathanoccupied/BabyBox/archive/refs/heads/main.zip)

| Objetivo | Como começar |
| --- | --- |
| [Dispositivo sem o Studio](docs/DEVICE.md) | Faça um backup, confira a soma de verificação e instale `BabyBox-2.0.0.irisfw` por USB. Não apague toda a memória flash. |
| Comunidade (após aprovação) | No Vibe Mode, conecte-se à rede em **Settings → Wi-Fi**. Em **Download**, digite o código de seis dígitos, confirme o nome e baixe o aplicativo. Selecione **Run**. |
| [Studio com Docker](docs/INSTALL.md) | Recomendamos Python 3.12 e Docker Compose 2.20 ou superior. Descompacte o código, inicie o Docker e execute `python3 babybox.py`. Você também pode usar `Start.cmd` no Windows ou `./Start.command` no macOS. |
| Studio sem Docker | No macOS ou Linux, instale Python 3.12, OpenSSL e FFmpeg com ffprobe. Execute os comandos abaixo. A demonstração funciona apenas neste computador e não permite pareamento. Use `Ctrl+C` para encerrar. |
| [Studio Lite na Cloudflare](docs/CLOUDFLARE.md) | O botão abaixo cria um site de acesso público. Os exercícios e arquivos de mídia ficam apenas no navegador em uso. A versão Lite não oferece pareamento, transcodificação nem IA. |
| [Sincronização em casa](docs/BUILD.md) | Substitua `LAN_IP` pelo IPv4 local do servidor e execute `python3 babybox.py --lan LAN_IP` com Docker. Compile e instale o firmware da sua rede, conecte o dispositivo ao Wi-Fi e faça o pareamento por USB. |

[![Implantar o Studio Lite na Cloudflare](https://deploy.workers.cloudflare.com/button)](https://deploy.workers.cloudflare.com/?url=https://github.com/jonathanoccupied/BabyBox)

**Demonstração sem Docker.** Abra a pasta descompactada que contém `babybox.py` e execute os comandos a seguir.

```bash
python3 -m venv .venv
source .venv/bin/activate
python3 -m pip install -r tools/studio/requirements-local.txt
python3 babybox.py --local
```

Nas duas demonstrações, abra o [Studio](https://127.0.0.1:8845) no mesmo computador. [Confira a impressão digital do certificado TLS](docs/INSTALL.md) e entre com o usuário `parent` e a senha do arquivo indicado pelo terminal.

## O que fazer no BabyBox

<img src="docs/assets/device.png" width="24%" alt="Tela inicial"> <img src="docs/assets/reading.png" width="24%" alt="Encontre o peixe"> <img src="docs/assets/ramp.png" width="24%" alt="Rampa"> <img src="docs/assets/pond.png" width="24%" alt="Afunda ou flutua?">

- **Aprender a ler.** Toque no livro, ouça e escolha um dos dois caracteres. Ao acertar, veja a ordem dos traços. Cada rodada tem três perguntas. Comece com 9 caracteres offline. Após o pareamento com o Studio, o curso oferece 3.000 caracteres e 635 palavras e expressões.
- **Fazer experimentos.** Toque no frasco ou deslize para a direita na tela inicial. As 135 fases sobre bolinhas, água, equilíbrio, luz e engenharia funcionam offline por toque. Tanto a leitura quanto o laboratório são acessados pela tela.
- **Deixar um recado.** O ícone do microfone abre o gravador. Mesmo após um pedido por voz, é preciso tocar no microfone central para gravar até 20 segundos. Deslize para a esquerda na tela inicial para ouvir o recado offline.
- **Vídeos, fotos e música.** Toque na TV ou nos fones e deslize para os lados para trocar de categoria. Escolha uma das quatro miniaturas para abrir um vídeo em tela cheia. Toque no centro para pausar ou continuar. No álbum, deslize para cima ou para baixo para mudar de foto enquanto a música toca em segundo plano. O firmware traz um som de trem como exemplo. A biblioteca de músicas, fotos e vídeos da família começa vazia. Adicione suas mídias pelo Studio. Os itens em cache funcionam offline.
- **Usar comandos fixos.** Na tela inicial, toque no ursinho Xiaote. Com o firmware compilado a partir de `main`, você também pode dizer “小特小特” (*Xiǎotè Xiǎotè*) ou “你好小特” (*Nǐ hǎo Xiǎotè*) em mandarim. A ativação por voz só funciona na tela inicial. Espere Xiaote responder antes de dar um comando. O dispositivo reconhece offline comandos como “听歌” (ouvir música), “看视频” (ver um vídeo) e “回家” (voltar ao início). Para reproduzir algo, é preciso ter mídia disponível.
- **Ajustar o dispositivo.** Pressione o botão laranja para configurar volume, brilho, tempo até a tela apagar e Wi-Fi.

**Economia de energia no firmware compilado a partir do código-fonte.** Use o botão laranja AI para ajustar o tempo até a tela apagar. O padrão é 1 minuto. Toque na tela para acendê-la. Com a bateria, o aparelho desliga após cerca de 10 minutos adicionais de inatividade. A música continua tocando com a tela apagada.

## O que a família gerencia no BabyBox Studio

Execute o Studio em um computador ou NAS e acesse pelo navegador. Consulte a [lista de recursos](docs/FEATURES.md) e o [guia para famílias](docs/LEARN.md), em inglês.

- **Biblioteca.** Envie vários arquivos de uma vez. O Studio os converte para o dispositivo. Busque por título ou nome alternativo, compare a foto original com a prévia do recorte quadrado ou salve um trecho de vídeo sem alterar o original. Ative ou suspenda a reprodução de cada item. A mudança chega ao dispositivo na próxima sincronização.
- **Recados de voz.** Grave até 60 segundos pelo navegador. Após o pareamento, o Studio também guarda cópias dos recados gravados no dispositivo. Por padrão, essas cópias ficam fora da lista de reprodução até que você as libere.
- **Aprendizagem e conexão.** Em **识字进度**, acompanhe os exercícios dos últimos sete dias, os acertos de primeira, as respostas com ajuda e as próximas revisões. Em **使用指南**, confira separadamente o pareamento, o reconhecimento de fala, a conversa e a síntese de voz.

### Conversar e controlar o BabyBox em mandarim

O dispositivo inclui instruções gravadas. Para ler novas respostas, o Studio usa **eSpeak NG** localmente nos modos suave, animado ou tranquilo. O reconhecimento de fala e a IA começam desativados. O **Vosk** reconhece a fala e o **Piper** lê as respostas, ambos localmente. Para conversar em linguagem natural, pareie o dispositivo e combine o reconhecimento de fala com um modelo de IA que possa chamar ferramentas. Use **Ollama** na rede local, DeepSeek, OpenAI, Qwen ou um serviço compatível. O Doubao é opcional para reconhecimento e síntese de voz.

Com essa configuração, você pode fazer perguntas, abrir as listas de vídeos, músicas, recados e fotos ou voltar à tela inicial. Experimente “打开相册” (Abra o álbum de fotos), “听我的第二条留言” (Toque meu segundo recado) ou “把音量调到30” (Ajuste o volume para 30). Também dá para procurar conteúdos liberados e controlar a reprodução.

Se você continuar a conversa em até 90 segundos na mesma sessão, o Studio pode usar as últimas três perguntas e respostas como contexto. Esse intervalo não define quando os dados são apagados. Para guardar uma preferência, peça explicitamente “记住我最喜欢蓝色” (Lembre que minha cor favorita é azul). Cada dispositivo tem espaço no Studio para uma preferência de cada tipo (cor, animal, comida, música e passatempo). Quem usa o mesmo dispositivo compartilha essas preferências. Você pode consultá-las, atualizá-las ou apagá-las individualmente ou de uma só vez.

Serviços na nuvem podem receber áudio, texto, títulos de mídia e preferências consultadas, além de gerar cobranças. Antes de ativá-los, consulte os guias de [privacidade](docs/PRIVACY.md), [vozes](tools/VOICES.md) e [provedores](tools/studio/PROVIDERS.md).

## Teste o Studio com Docker

Instale o Python 3.10 ou superior e o Docker com Compose v2.20 ou superior. Inicie o Docker e execute o comando na pasta que contém `babybox.py`. A primeira execução baixa as dependências.

```sh
python3 babybox.py
```

No Windows, use `py babybox.py` no PowerShell ou clique duas vezes em `Start.cmd`. No macOS, você também pode executar `./Start.command`.

1. Abra [https://127.0.0.1:8845](https://127.0.0.1:8845) no mesmo computador. Confira se a impressão digital do certificado autoassinado corresponde à exibida no terminal. Entre com o usuário `parent` e a senha do arquivo indicado pelo inicializador.
2. Em **识字进度** (progresso da leitura), procure 鱼, 山 e 小 na seção **看图启蒙** (fichas ilustradas). É possível consultar a lista antes de parear o dispositivo.
3. Volte para **素材库** (biblioteca), selecione **添加素材** (adicionar mídia) e envie um desenho seu. A demonstração local e a instalação em rede usam bibliotecas separadas. Uma biblioteca nova começa vazia.

![Dados de exemplo no Studio com vídeo, música, imagem e recado de voz](docs/assets/studio.png)

## Conecte o BabyBox em casa

Substitua `LAN_IP` pelo endereço IPv4 do computador ou NAS que executa o Studio na rede local. É preciso baixar os modelos de voz uma vez.

```sh
python3 babybox.py --lan LAN_IP --offline-voice
```

Esse comando ativa Vosk e Piper localmente. A conversa com IA é configurada à parte. O firmware público funciona de forma independente. Para sincronizar, compile uma versão para sua rede, configure o Wi-Fi e faça o pareamento. Siga os guias de [instalação](docs/INSTALL.md) e [firmware](docs/BUILD.md). Use uma rede confiável e mantenha as portas fechadas para a internet.

## Participe

Ajude a corrigir a pronúncia, propor atividades ou facilitar a instalação. Informe a versão, como reproduzir o problema e os resultados esperado e observado. Use exemplos fictícios. Proteja os dados das crianças, identificadores de dispositivos, endereços e credenciais. Veja as fontes e licenças nos [materiais do curso](tools/studio/LESSONS.md).

[Código do dispositivo](components/app_hello/) · [Studio](tools/studio/) · [Contribuições](CONTRIBUTING.md) · [Novidades](CHANGELOG.md) · [Segurança](SECURITY.md) · [Licenças](THIRD_PARTY.md)
