[English](README.md) · [简体中文](README.zh-CN.md) · [繁體中文](README.zh-TW.md) · [日本語](README.ja.md) · [한국어](README.ko.md) · [Español](README.es.md) · **Français** · [Deutsch](README.de.md) · [Português (Brasil)](README.pt-BR.md)

![BabyBox pour découvrir les caractères chinois et faire des expériences en famille](docs/assets/cover-global.png)

[Installation](docs/INSTALL.md) · [Activités en famille](docs/LEARN.md) · [Voix](tools/VOICES.md) · [IA et reconnaissance vocale](tools/studio/PROVIDERS.md) · [Confidentialité](docs/PRIVACY.md) · [Micrologiciel](docs/BUILD.md)

# BabyBox

**Transformez votre ESP-Mosaico en un petit coffret pour apprendre et jouer en famille.** Touchez le livre pour écouter la prononciation de 鱼 (*yú*, poisson), puis cherchez un poisson dans un album illustré. Faites glisser le doigt vers la droite pour entrer dans le laboratoire. Si vous lâchez la balle en haut de la rampe, fera-t-elle sonner la clochette ?

Les premières activités de lecture en chinois, les expériences et les messages vocaux fonctionnent hors ligne. **BabyBox Studio** s’installe sur un ordinateur ou un NAS à la maison. **Aucun compte dans le cloud ni service vocal payant n’est nécessaire.**

Ce guide est en français. L’appareil et Studio affichent les menus en chinois simplifié. Les leçons et les consignes vocales sont en mandarin. Les guides détaillés sont en anglais.

## Choisir une installation

[Télécharger le micrologiciel hors ligne et les sommes de contrôle](https://github.com/jonathanoccupied/BabyBox/releases/latest) · [Télécharger les sources de Studio (ZIP)](https://github.com/jonathanoccupied/BabyBox/archive/refs/heads/main.zip)

| Objectif | Marche à suivre |
| --- | --- |
| [Appareil autonome](docs/DEVICE.md) | Sauvegardez vos données, vérifiez la somme de contrôle et installez `BabyBox-2.0.0.irisfw` par USB. N’effacez pas toute la mémoire flash. |
| Communauté (après validation) | En Vibe Mode, connectez-vous via **Settings → Wi-Fi**. Ouvrez **Download**, entrez le code à six chiffres, vérifiez le nom et téléchargez l’application. Choisissez **Run**. |
| [Studio avec Docker](docs/INSTALL.md) | Nous conseillons Python 3.12 et Docker Compose 2.20 ou ultérieur. Décompressez les sources, lancez Docker puis exécutez `python3 babybox.py`. Vous pouvez aussi lancer `Start.cmd` sous Windows ou `./Start.command` sous macOS. |
| Studio sans Docker | Sur macOS ou Linux, installez Python 3.12, OpenSSL et FFmpeg avec ffprobe. Exécutez les commandes ci-dessous. Cette démo reste sur cet ordinateur, sans association avec l’appareil. `Ctrl+C` l’arrête. |
| [Studio Lite sur Cloudflare](docs/CLOUDFLARE.md) | Le bouton ci-dessous déploie un site public. Les exercices et les médias restent dans votre navigateur. L’association, le transcodage et l’IA sont indisponibles. |
| [Synchronisation à la maison](docs/BUILD.md) | Remplacez `LAN_IP` par l’adresse IPv4 locale de l’hôte puis lancez `python3 babybox.py --lan LAN_IP` avec Docker. Compilez et installez votre micrologiciel privé, connectez l’appareil au Wi-Fi et associez-le par USB. |

[![Déployer Studio Lite sur Cloudflare](https://deploy.workers.cloudflare.com/button)](https://deploy.workers.cloudflare.com/?url=https://github.com/jonathanoccupied/BabyBox)

**Démo sans Docker.** Ouvrez le dossier décompressé contenant `babybox.py` et lancez ces commandes.

```bash
python3 -m venv .venv
source .venv/bin/activate
python3 -m pip install -r tools/studio/requirements-local.txt
python3 babybox.py --local
```

Pour les deux démos sur ordinateur, ouvrez [Studio](https://127.0.0.1:8845) sur la même machine. [Vérifiez l’empreinte du certificat TLS](docs/INSTALL.md), puis connectez-vous avec `parent` et le mot de passe du fichier indiqué dans le terminal.

## Jouer avec BabyBox

<img src="docs/assets/device.png" width="24%" alt="Accueil"> <img src="docs/assets/reading.png" width="24%" alt="Trouver le poisson"> <img src="docs/assets/ramp.png" width="24%" alt="La rampe"> <img src="docs/assets/pond.png" width="24%" alt="Flotter ou couler">

- **Lecture.** Touchez le livre, écoutez la prononciation et choisissez entre deux caractères. En cas d’erreur, écoutez le caractère choisi et réessayez. Une fois la bonne réponse trouvée, observez l’ordre des traits. Chaque série compte trois questions. L’appareil contient 9 caractères. Après association, le parcours s’étend à 3 000 caractères et 635 mots et expressions.
- **Sciences.** Touchez la fiole ou balayez l’accueil vers la droite. Les 135 niveaux explorent les balles, l’eau, l’équilibre, la lumière et l’ingénierie. Tous se jouent au toucher, certains aussi en inclinant le boîtier. Touchez l’ampoule pour obtenir un indice. L’appareil garde la trace des niveaux réussis.
- **Vidéos et photos.** Touchez le téléviseur pour voir les vidéos. Balayez deux fois vers la gauche pour accéder aux photos. Touchez une vignette pour passer en plein écran ou le centre d’une vidéo pour la mettre en pause. Parmi les médias fournis par Studio, seuls ceux en cache restent accessibles hors ligne.
- **Musique.** Touchez le casque pour parcourir les morceaux ou, si la liste est vide, entendre un bruit de train. Touchez un titre pour lancer, suspendre ou reprendre la lecture. La musique continue pendant que vous regardez les photos.
- **Messages.** Touchez le micro à l’accueil, puis celui du centre pour enregistrer jusqu’à 20 secondes. Touchez à nouveau pour sauvegarder et réécouter. Pour retrouver les messages, balayez l’accueil vers la gauche.
- **Réglages.** Le bouton orange « AI » ouvre les réglages du volume, de la luminosité, du délai de mise en veille de l’écran et du Wi-Fi.

### Parler à l’ourson en mandarin

Sur l’écran d’accueil, touchez l’ourson Xiaote. Avec le micrologiciel compilé depuis `main`, vous pouvez aussi dire « 小特小特 » (*Xiǎotè Xiǎotè*) ou « 你好小特 » (*Nǐ hǎo Xiǎotè*). Le réveil vocal fonctionne uniquement sur l’écran d’accueil. Attendez que Xiaote vous salue avant de donner une consigne. En mode autonome, l’appareil reconnaît des commandes prédéfinies comme « 我要留言 » (« Je veux laisser un message »).

Pour dialoguer avec l’ourson, associez l’appareil à Studio et configurez la reconnaissance vocale, un modèle de langage capable d’appeler des outils et la synthèse vocale. Dites « 打开相册 » (« Ouvre l’album photo »), demandez à écouter un morceau de la médiathèque, réglez le volume ou posez une question. Si vous enchaînez dans les 90 secondes, Studio peut s’appuyer sur les 3 derniers échanges de la même session.

Essayez « 记住我最喜欢蓝色 » (« Retiens que ma couleur préférée est le bleu »). Sur demande explicite, Studio peut mémoriser, modifier ou oublier une préférence par catégorie et par appareil (couleur, animal, aliment, musique et loisir). Ces préférences sont partagées entre les utilisateurs du boîtier. N’y incluez aucune information permettant d’identifier un enfant.

**Économie d’énergie avec le micrologiciel compilé depuis les sources.** Le bouton orange AI permet de régler la mise en veille de l’écran, fixée à 1 minute par défaut. Touchez l’écran pour le rallumer. Sur batterie, la boîte s’éteint après environ 10 minutes supplémentaires d’inactivité. La musique continue même quand l’écran est éteint.

## Gérer les contenus avec BabyBox Studio

- **Médiathèque.** Importez plusieurs fichiers à la fois. Studio les convertit pour l’appareil. Recherchez un titre ou un alias, comparez l’original d’une photo à son recadrage carré centré ou enregistrez un extrait vidéo sans modifier l’original. Activez ou suspendez l’accès à chaque contenu. Le changement prend effet à la prochaine synchronisation réussie.
- **Messages vocaux.** Enregistrez jusqu’à 60 secondes dans le navigateur. Une fois associé, l’appareil sauvegarde automatiquement ses messages dans Studio, y compris les anciens. Ces copies restent privées et leur lecture à la demande est désactivée par défaut.
- **Suivi.** Consultez le bilan de lecture des 7 derniers jours, les bonnes réponses avec ou sans indice et les prochaines révisions. Dans **使用指南** (guide d’utilisation), vérifiez l’association, la reconnaissance vocale, le dialogue et la synthèse vocale.

[Guide des fonctionnalités](docs/FEATURES.md) · [Idées d’activités en famille](docs/LEARN.md)

## Essayer Studio avec Docker

Installez Python 3.10 ou une version ultérieure et Docker avec Compose v2.20 ou une version ultérieure. Lancez Docker, puis exécutez cette commande dans le dossier contenant `babybox.py`. La première compilation nécessite une connexion Internet pour télécharger les dépendances.

```sh
python3 babybox.py
```

Sous Windows, exécutez `py babybox.py` dans PowerShell. Vous pouvez aussi double-cliquer sur `Start.cmd` sous Windows ou exécuter `./Start.command` sous macOS.

1. Sur ce même ordinateur, ouvrez [https://127.0.0.1:8845](https://127.0.0.1:8845). N’acceptez le certificat autosigné que si son empreinte SHA-256 correspond à celle du terminal. Connectez-vous avec l’identifiant `parent` et le mot de passe du fichier `password.txt`. Le terminal indique son emplacement au démarrage.
2. Ouvrez **识字进度** (progrès en lecture), puis cherchez 鱼, 山 et 小 dans **看图启蒙** (premiers caractères en images). Vous pouvez parcourir la liste des caractères avant même d’associer l’appareil.
3. Revenez à **素材库** (médiathèque) et choisissez **添加素材** (ajouter un média) pour importer l’un de vos dessins. La version d’essai et l’installation sur le réseau domestique ont chacune leur propre médiathèque, vide au départ. La capture ci-dessous utilise des données fictives.

![Médiathèque de BabyBox Studio avec une vidéo, de la musique, une image et un message vocal en pause](docs/assets/studio.png)

## Connecter BabyBox à la maison

Remplacez `LAN_IP` par l’adresse IPv4 privée **de l’ordinateur ou du NAS qui héberge Studio** sur votre réseau domestique. Les modèles vocaux nécessaires au fonctionnement hors ligne sont téléchargés une seule fois.

```sh
python3 babybox.py --lan LAN_IP --offline-voice
```

Cette commande lance Studio et configure Vosk et Piper en local. Le dialogue avec l’IA se configure séparément. Le micrologiciel distribué publiquement ne contient aucun paramètre propre à votre réseau. Pour synchroniser l’appareil, compilez et installez un micrologiciel adapté à votre installation de Studio, configurez le Wi-Fi, puis associez l’appareil à Studio.

Consultez le [guide d’installation](docs/INSTALL.md) pour les certificats et les comptes, puis le [guide du micrologiciel](docs/BUILD.md) pour préparer l’appareil. Réservez les ports 8844 (appareil) et 8845 (interface des parents) à un réseau local de confiance. Ne les exposez pas à Internet.

## Choisir une voix et activer les conversations à la demande

Les consignes vocales en mandarin sont intégrées à l’appareil. Par défaut, Studio lit les réponses à voix haute en local avec **eSpeak NG**. Trois réglages permettent de choisir un ton doux, enjoué ou posé. **Piper** fonctionne aussi en local.

Pour dialoguer, vous pouvez associer la reconnaissance vocale de **Vosk** à un modèle local hébergé par **Ollama**, ou choisir DeepSeek, OpenAI, Qwen ou un service compatible. La reconnaissance et la synthèse vocales de Doubao sont facultatives.

Les services dans le cloud peuvent recevoir des enregistrements ou du texte et facturer les requêtes. Avant de les activer, consultez le [guide de confidentialité](docs/PRIVACY.md), les [options de voix](tools/VOICES.md) et les [réglages des fournisseurs](tools/studio/PROVIDERS.md).

## Participer au projet

Vos corrections de prononciation, vos idées d’activités en famille et vos suggestions pour simplifier l’installation sont les bienvenues. Pour signaler un problème, précisez la version, les étapes à suivre pour le reproduire, le résultat attendu et le résultat observé. Utilisez des données fictives. Ne publiez aucune information concernant des enfants, aucun identifiant d’appareil, aucune adresse et aucun secret de connexion. Les [notes sur le cours](tools/studio/LESSONS.md) indiquent les sources et les licences des ressources.

[Code de l’interface de l’appareil](components/app_hello/) · [Code de Studio](tools/studio/) · [Compilation et tests](docs/BUILD.md)

[Guide de contribution](CONTRIBUTING.md) · [Historique des versions](CHANGELOG.md) · [Sécurité](SECURITY.md) · [Licences et remerciements](THIRD_PARTY.md)
