# BabyBox Studio Lite on Cloudflare

**English** · [简体中文](CLOUDFLARE.zh-CN.md)

[Home](../README.md) · [Full Studio on Docker](INSTALL.md) · [Privacy](PRIVACY.md)

Use Studio Lite to plan a lesson or organize materials on a computer without installing Docker. Cloudflare serves a public web app. Its menus are in Simplified Chinese. Each browser has a separate library and practice list.

[![Deploy Studio Lite to Cloudflare](https://deploy.workers.cloudflare.com/button)](https://deploy.workers.cloudflare.com/?url=https://github.com/jonathanoccupied/BabyBox)

1. Sign in to Cloudflare and connect a GitHub or GitLab account. The [official deployment flow](https://developers.cloudflare.com/workers/platform/deploy-buttons/) creates a copy of this public repository and configures Workers Builds in your account.
2. Choose a new repository and Worker name. Use the repository root and keep the detected `cf` commands. Review your account limits, permissions and any charges before confirming. No AI keys, R2 bucket, household configuration or device pairing information are needed.
3. When the build succeeds, open the deployed Worker URL. Under **识字计划** (study plan), search for 鱼. Choose **想练习** (practice) or **已认识** (known). Reload, filter by the same mark and check that the card is there. Tap the same mark again to clear it. **打印本页** prints the current page.
4. Under **素材库 → 添加素材** (library → add), try a drawing. You can preview, search, rename or remove files. Each file is limited to 100 MiB and must be playable in your browser.

![Studio Lite showing Mandarin reading cards](assets/studio-lite.png)

## Where the data lives

The static site contains the public course, interface and three illustrations. It uses localStorage for practice marks and IndexedDB for media. Anyone using the same browser profile on the same site can see them. Clearing site data, browser eviction, changing domains or using a private window can make them unavailable. Keep the originals. Use a deployment you control, review updates and avoid sensitive family data. The hosting service receives website requests.

Lite has no server-side media processing, device pairing, automatic progress reports, speech service or chat. To sync a box, [run Studio on your home network](INSTALL.md) and [build paired firmware](BUILD.md). Keep the home service private.

## Test or deploy from a terminal

Use Node.js 22.18+ or 24 and npm. Start in a clean copy of the repository. The commands below build and validate the deployment without publishing it.

```sh
npm ci
npm test
npm run build
npx cf deploy --prebuilt --dry-run
```

For local development, run `npm run dev` and open the local URL it prints. With Python Playwright and Chromium installed, run `python3 tests/test_studio_lite.py` after building to check the shipped file list and the browser flows.

If the button cannot connect your Git account, you can deploy the same build yourself. Check the Worker name in [cloudflare.config.ts](../cloudflare.config.ts), sign in using `npx cf auth login`, confirm the destination with `npx cf auth whoami` and run `npx cf deploy --prebuilt`. The last command publishes the site. Only deploy the build produced by [Cloudflare CLI](https://developers.cloudflare.com/cf/projects/). Never upload your source folder or Studio data directory as website files.
