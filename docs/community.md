# BabyBox · 识字与科学实验室

## 今天，给小熊「小特」出一道题

先在盒子上找到「鱼」字，再去实验室试试哪些东西会浮起来。配好语音助手后，回到首页，点小熊，等小特回应后问「为什么铁船能浮起来？」最后把自己的解释录下来，和家人一起听。

## 设备端 · 孩子可以做什么

1. **和小特说话**　在首页点小熊。使用 GitHub `main` 源码构建的固件时，也可以用普通话说「小特小特」或「你好小特」。语音唤醒仅在首页生效，设备在本地识别，不保存或上传唤醒音频。等小特回应后再说指令。单机有「听歌」「暂停」等固定口令。配好语音助手后，可以说「打开相册」「我想听儿歌」「播放小火车的视频」，也可以问「为什么木头能浮起来？」再追问「那铁船呢？」。对话支持本地 Ollama、DeepSeek、OpenAI、通义千问和支持工具调用的兼容模型。
2. **记住小偏好**　试试「记住我最喜欢蓝色」「我喜欢什么颜色？」「忘记我喜欢的颜色」。颜色、动物、食物、音乐和兴趣各可保存一项，同一台设备共用。同一会话在上轮回答后 90 秒内最多沿用最近三轮。不要说出姓名、学校或家庭住址。
3. **视频播放**　点电视，在四宫格选片。轻点中央暂停或继续，上下滑动换片。家庭视频由家长添加，离线可播放已有可用缓存的内容。
4. **听音乐、听故事**　点耳机选曲，顺序播放。回到首页、看照片时也能继续听。单机可试听小火车音效。
5. **看家庭相册**　在媒体列表左右滑动切换分类。点开照片，上下滑动换一张，边看边讲画面里的故事。
6. **给家人留言**　进入录音页，点中央麦克风开始，每条最长 20 秒。首页向左滑可以看波形、听回放。语音指令只能打开录音页。
7. **看图识字**　点小书，听音二选一，选错重试，选对看笔顺。每轮三题。单机内置 9 个字，配对后可按进度学习 3,000 个汉字和 635 个词句。
8. **动手做实验**　点烧瓶或从首页向右滑。小球、水、平衡、光影各 30 关，再加上 15 关工程挑战。135 关全部可以触摸操作，部分还能倾斜盒子。进度存在设备里。
9. **日常设置**　按橙色 AI 实体键调音量、亮度和熄屏时间，或进入 Wi-Fi 设置。

## 管理端 · 家长可以做什么

1. **整理家庭素材**　在自托管的 BabyBox Studio 批量添加视频、音乐和照片。工作台自动转码，可以试听、修改标题和别名，预览方形裁切。
2. **把长视频剪成一小段**　在时间轴选起点和终点，另存新片段，保留原片。
3. **决定盒子上能看到什么**　启用或暂停单项素材，设备下次成功同步后更新。暂停点播会保留原件。
4. **双向语音留言**　家长可以在浏览器录制最长 60 秒的回复，试听后再发送。配对后，盒子里已有的录音也可能同步到 Studio，默认暂停点播。
5. **看见学习过程**　浏览分阶段字表，查看近七天首次作答和提示情况，查单字、词句练习和下一次复习时间。
6. **查看语音服务和数据去向**　「使用指南」分别显示配对、语音识别、对话和朗读状态。服务选择和凭据由家长在部署端设置。

## 怎么装，哪些需要联网

- **单机**　更新前先备份。安装通用固件后，识字入门、全部实验、录音回听都能离线使用。
- **先在电脑上试**　准备 Python 和 Docker Compose，在源码目录运行 `python3 babybox.py`。macOS 和 Linux 还有免 Docker 演示方式。
- **接入家庭工作台**　在可信局域网部署 Studio，为自己的服务器单独构建配对固件，连接 Wi-Fi 并通过 USB 配对。通用固件没有预设家庭服务器。
- **开启对话**　内置语音不依赖付费服务。可用 Vosk 识别、Ollama 对话、Piper 或 eSpeak NG 本地朗读。模型首次下载需要联网。新安装默认关闭对话，选用云服务前请了解音频和文字会发往何处。请家长陪孩子一起核实回答。

[开源项目](https://github.com/jonathanoccupied/BabyBox) · [安装指南](https://github.com/jonathanoccupied/BabyBox/blob/main/docs/INSTALL.zh-CN.md) · [亲子玩法](https://github.com/jonathanoccupied/BabyBox/blob/main/docs/LEARN.zh-CN.md) · [固件与配对](https://github.com/jonathanoccupied/BabyBox/blob/main/docs/BUILD.zh-CN.md) · [隐私](https://github.com/jonathanoccupied/BabyBox/blob/main/docs/PRIVACY.zh-CN.md) · [许可与署名](https://github.com/jonathanoccupied/BabyBox/blob/main/THIRD_PARTY.zh-CN.md)

项目使用 AI 辅助编程。原创代码采用 Apache-2.0，第三方素材和组件按各自许可使用。

## BabyBox in English

Learn Mandarin, try 135 hands-on experiments and record what you discovered. Pair your own Studio to share videos, music, photos and voice messages and follow reading progress. Optional speech recognition, conversation and narration can all run locally.
