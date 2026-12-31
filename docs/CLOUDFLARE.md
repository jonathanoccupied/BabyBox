# BabyBox Studio Lite on Cloudflare

**English** · [简体中文](CLOUDFLARE.zh-CN.md)

[Home](../README.md) · [Full Studio on Docker](INSTALL.md) · [Privacy](PRIVACY.md)

**Play first.** Open a running Lite site at `#play`. Visitors need no account. Drag the red ball up or down the left slope and release it. Tap the bear to switch between ringing the bell and staying quiet. The height slider also accepts arrow keys and Enter. Sound starts muted. The swinging bell shows a hit either way.

Once the ball stops and you meet the goal, choose **保存题卡** to save. Choose **换人挑战** to pass the challenge to someone else, then **重放题卡** to show how you did it. The latest saved card survives a reload. Try repeating the experiment on a real low ramp with one toy car.

**Tell a story together.** Open **接故事** (`#story`) for *A Paper Boat Delivers a Star*. Allow about three minutes for five scenes. The child chooses the lighthouse or a duckling’s nest. The adult adds wind or fog and finishes “The boat had just set off when…”. Ask the child to predict what might help, then point to a picture. Decide together where the star should stay. Try **看看另一种结局** to compare endings, **回到上一幕** to go back, or **从头再讲** to restart.

An adult reads this original story aloud. The child can participate by pointing. Once loaded it works offline without a microphone or speech service. Story choices live only on the current page and clear when you reload or change profiles.

**Use just one file at home.** Open `BabyBox-Lite.html`. To build it yourself with Node.js 24 and Python 3.10+, run `npm ci && npm run build:offline` in this revision. Open `build-release/BabyBox-Lite.html` directly in a browser. Browser storage for local files can vary. Export marks before moving the file or changing browsers. This leaves existing sites unchanged.

Menus are in Simplified Chinese. To run your own copy, use the local development instructions below or deploy a public site using a Cloudflare and Git account.

[![Deploy Studio Lite to Cloudflare](https://deploy.workers.cloudflare.com/button)](https://deploy.workers.cloudflare.com/?url=https://github.com/jonathanoccupied/BabyBox)

1. Sign in to Cloudflare and connect a GitHub or GitLab account. The [official deployment flow](https://developers.cloudflare.com/workers/platform/deploy-buttons/) creates a copy of this public repository and configures Workers Builds in your account.
2. Choose a new repository and Worker name. Use the repository root and keep the detected `cf` commands. Review your account limits, permissions and any charges before confirming. No AI keys, R2 bucket, household configuration or device pairing information are needed.
3. When the build succeeds, open the deployed Worker URL. Under **识字计划** (study plan), search for 鱼. Choose **想练习** (practice) or **已认识** (known). Reload, filter by the same mark and check that the card is there. Tap the same mark again to clear it. **打印本页** prints the current page.
4. Under **素材库 → 添加素材** (library → add), try a drawing. You can preview, search, rename or remove files. Each file is limited to 100 MiB and must be playable in your browser.

![Studio Lite showing Mandarin reading cards](assets/studio-lite.png)

## Taking turns

Use the top-right picker. **家庭** (family) keeps your original puzzle and marks. **新芽** (sprout) and **星星** (star) have separate puzzles and marks. Switching reloads the page and discards pending imports and the undo buffer. Each tab can choose its own profile. Backups contain only the active profile’s marks. Check the target name in the import preview.

These three profiles share the media library. **访客** (guest) hides the library and keeps puzzles and marks in memory only until reload or profile change. Anyone can switch profiles. Keep private media off shared computers.

## Where the data lives

The last puzzle lives in localStorage. Practice marks and media use IndexedDB. Close old tabs before upgrading. The first visit to the family profile imports previous practice marks from the same site. Marking 鱼 and 山 in different tabs keeps both. Reload to see changes. If another tab has edited the same card, Lite cancels the entire write and shows the latest marks for review.

**Move practice marks.** In **识字计划** (`#read`), use **备份标记** to download a JSON file. On the other computer use **导入标记**, review the changes and confirm the merge. Unlisted marks stay in place. **撤销上次** can undo the latest edit or merge in this tab until reload. The file excludes the puzzle and library (`#library`).

Anyone using the same browser profile on the same site can see them. Clearing site data, browser eviction, changing domains or using a private window can make them unavailable. Keep the originals. Use a deployment you control, review updates and avoid sensitive family data. The hosting service receives website requests.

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

## Verify the ball trajectories

The browser interpolates samples from 121 release points on the [first device slope](../components/app_hello/lab/physics.c), without tilt or push. The bell and turnaround use the device event times. To verify the fixture after a physics change, run these commands from the repository root with a C11 compiler. Review any difference and bump the puzzle version when changing the trajectories.

```sh
out=$(mktemp -d)
cc -std=c11 -ffp-contract=off -Icomponents/app_hello/lab tools/lab/lite_tracks.c components/app_hello/lab/physics.c -lm -o "$out/track"
"$out/track" | cmp - tools/studio/lite/trajectories.json
```
