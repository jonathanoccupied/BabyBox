# 在 Cloudflare 一键部署 BabyBox Studio Lite

[English](CLOUDFLARE.md) · **简体中文**

[返回首页](../README.zh-CN.md) · [安装 Docker 家庭版](INSTALL.zh-CN.md) · [隐私](PRIVACY.zh-CN.md)

没有 NAS 或 Docker，也可以先给孩子选识字卡、打印练习和整理素材。Cloudflare 托管公开网页，每个浏览器各自保存学习标记和素材。

[![部署 Studio Lite 到 Cloudflare](https://deploy.workers.cloudflare.com/button)](https://deploy.workers.cloudflare.com/?url=https://github.com/jonathanoccupied/BabyBox)

1. 点按钮，登录 Cloudflare 并连接 GitHub 或 GitLab。[官方部署流程](https://developers.cloudflare.com/workers/platform/deploy-buttons/)会复制这份公开仓库，在自己的账号下配置 Workers Builds。
2. 给新仓库和 Worker 取名，保留仓库根目录和自动识别的 `cf` 构建命令。确认账号配额、权限和可能的费用后再部署。无需 AI 密钥、R2 存储桶、家庭配置或设备配对信息。
3. 构建成功后打开 Worker 的网址。在 **识字计划** 搜「鱼」，点 **想练习** 或 **已认识**，刷新后按标记筛选，确认还能找到它。再点一次同一标记可取消。点 **打印本页** 可以把这页卡片带到餐桌上。
4. 到 **素材库 → 添加素材** 导入一张画，可以预览、搜索、改名和移除。每份文件最多 100 MiB，图片、音频和视频需要当前浏览器支持。

![Studio Lite 识字计划与练习标记](assets/studio-lite.png)

## 内容保存在哪里

公开站点只提供界面、三张插图和公开课程。学习标记保存在 localStorage，素材保存在 IndexedDB。共用同一浏览器用户配置的人在同一网址可以看到它们。清除站点数据、浏览器回收空间、换域名或关闭隐私窗口都可能导致数据不可用。请保留原件，只在自己管理的站点使用，留意后续代码更新，避免导入家庭隐私资料。托管方仍会收到正常的网页访问请求。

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
