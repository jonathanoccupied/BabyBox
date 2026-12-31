# 在 Cloudflare 一键部署 BabyBox Studio Lite

[English](CLOUDFLARE.md) · **简体中文**

[返回首页](../README.zh-CN.md) · [安装 Docker 家庭版](INSTALL.zh-CN.md) · [隐私](PRIVACY.zh-CN.md)

**先玩一关**　打开已部署的 Lite 地址即可进入「别吵醒小熊」（`#play`），访客无需登录。点左坡，或拖动红球再松手。点小熊切换「碰响铃铛」与「保持安静」。也可用方向键移动起点滑杆，按回车放手。铃声默认关闭，碰到时仍能看到铃铛摆动。

等小球停稳，达成目标后点「保存题卡」。点「换人挑战」，让家人猜一猜从哪儿放手，再「重放题卡」看上一次保存的做法。只保留最近一张，刷新仍在。想换个玩法，试试同一辆玩具车从真实缓坡的两处滑下。

**再接一个故事**　点「接故事」（`#story`）打开《纸船送星星》。五幕约 3 分钟，没有倒计时。孩子选去灯塔还是小鸭的窝，家长选大风或浓雾，接一句“船刚出发，忽然……”。让孩子猜一猜会怎样，指给你看怎样帮小船。最后一起决定星星留在岸边还是飞回天空。点「看看另一种结局」，找一找画面有什么变化。也可以回到上一幕或从头再讲。

这是亲子共读的原创故事。家长读出情节，孩子可以只用手指选图。网页加载后不需要网络、语音服务或麦克风。故事选择只在当前页面有效，刷新或换档案后重来。

**只在家里玩**　有 `BabyBox-Lite.html` 就直接打开。自行打包请用 Node.js 24 和 Python 3.10+，在本版本源码根目录执行 `npm ci && npm run build:offline`。将 `build-release/BabyBox-Lite.html` 复制到电脑上，用浏览器打开。没有上传或账户步骤。浏览器对本地文件存储的策略不同，换路径、设备或浏览器前先导出标记。旧版代码和已部署站点不会自动更新。

还没有 Lite 网址？在本机运行文末的开发命令即可体验，或用下方按钮自己部署公开站点。部署者需要 Cloudflare 和 Git 账户。

[![部署 Studio Lite 到 Cloudflare](https://deploy.workers.cloudflare.com/button)](https://deploy.workers.cloudflare.com/?url=https://github.com/jonathanoccupied/BabyBox)

1. 点按钮，登录 Cloudflare 并连接 GitHub 或 GitLab。[官方部署流程](https://developers.cloudflare.com/workers/platform/deploy-buttons/)会复制这份公开仓库，在自己的账号下配置 Workers Builds。
2. 给新仓库和 Worker 取名，保留仓库根目录和自动识别的 `cf` 构建命令。确认账号配额、权限和可能的费用后再部署。无需 AI 密钥、R2 存储桶、家庭配置或设备配对信息。
3. 构建成功后打开 Worker 的网址。在 **识字计划** 搜「鱼」，点 **想练习** 或 **已认识**，刷新后按标记筛选，确认还能找到它。再点一次同一标记可取消。点 **打印本页** 可以把这页卡片带到餐桌上。
4. 到 **素材库 → 添加素材** 导入一张画，可以预览、搜索、改名和移除。每份文件最多 100 MiB，图片、音频和视频需要当前浏览器支持。

![Studio Lite 识字计划与练习标记](assets/studio-lite.png)

## 换一个人玩

右上角的「家庭」保留原来的题卡和识字标记。「新芽」和「星星」各有独立的题卡和标记。换档案会重新载入页面，撤销记录和未确认的导入会清空。不同标签页可选不同档案。备份文件只含当前档案的标记，导入前先看清确认框中的目标档案。

这三个档案共用素材库。选「访客」可临时玩和标记，无法进入素材库。刷新或切换档案会清空访客题卡和标记。档案只用于区分进度，任何人都能切回其他档案。共用电脑请勿导入私密素材。

## 内容保存在哪里

题卡保存在 localStorage，识字标记和素材保存在 IndexedDB。升级前关闭旧标签，首次打开新版「家庭」会从同一网址迁移旧版识字标记。两个新版标签分别标记「鱼」和「山」都会保留。重新加载可查看最新标记。同一张卡发生冲突时整笔改动取消，请先核对提示再操作。

**迁移标记**　打开「识字计划」（`#read`），点「备份标记」下载 JSON。另一台电脑上点「导入标记」，检查改动和覆盖数量，再确认合并。文件未列出的卡片维持原样。刷新前可撤销本标签最近一次标记或合并。备份不含题卡和「素材库」（`#library`）的文件。

共用同一浏览器用户配置的人在同一网址可以看到它们。清除站点数据、浏览器回收空间、换域名或关闭隐私窗口都可能导致数据不可用。请保留原件，只在自己管理的站点使用，留意后续代码更新，避免导入家庭隐私资料。托管方仍会收到正常的网页访问请求。

Lite 不提供服务端转码、设备配对、自动学习报告、语音服务和对话。要让盒子同步素材，请在家庭局域网[安装 Studio](INSTALL.zh-CN.md)，再[构建配对固件](BUILD.zh-CN.md)。家庭服务端口无需开放到公网。

## 用命令行检查或部署

准备 Node.js 22.18+ 或 24 和 npm，在干净的仓库根目录运行下面的命令。最后一行只做预检。

```sh
npm ci
npm test
npm run build
npx cf deploy --prebuilt --dry-run
```

本地开发可运行 `npm run dev`，打开终端给出的本机地址。安装 Python Playwright 和 Chromium 后，构建完成再运行 `python3 tests/test_studio_lite.py`，可检查发布文件清单和浏览器交互。

若按钮无法连接 Git 账号，也可自行发布。先核对 [cloudflare.config.ts](../cloudflare.config.ts) 的 Worker 名称，用 `npx cf auth login` 登录，再用 `npx cf auth whoami` 核对账号。执行 `npx cf deploy --prebuilt` 会正式发布站点。只发布 [Cloudflare CLI](https://developers.cloudflare.com/cf/projects/) 生成的构建产物。切勿将源码目录或 Studio 的数据目录当作网站文件上传。

## 开发者如何核对小球轨迹

试玩使用[设备第一关](../components/app_hello/lab/physics.c)的水平、无推力轨迹。网页插值显示 121 个起点的采样，并保留实际触铃或回落时刻。无需在浏览器运行固件。更改物理模型后，用 C11 编译器在仓库根目录复核以下数据。若输出变化，先检查兼容性并更新题卡版本。

```sh
out=$(mktemp -d)
cc -std=c11 -ffp-contract=off -Icomponents/app_hello/lab tools/lab/lite_tracks.c components/app_hello/lab/physics.c -lm -o "$out/track"
"$out/track" | cmp - tools/studio/lite/trajectories.json
```
