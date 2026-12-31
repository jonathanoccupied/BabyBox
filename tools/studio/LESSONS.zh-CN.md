# BabyBox · 小特识字课程

[English](LESSONS.md) · **简体中文**

每轮只玩三题。第一次见到一个字，先听读，再从两个字里找出来。选错后，点过的字变灰，孩子可以再听、再选。选对以后看笔画逐笔出现。小朋友可以用手指跟着比划，不要求临摹、计时或完成每日任务。

家长看到的“独立”只表示这道题首次选对。看过新字后立即答对，与隔天仍然认得是两种不同的表现。可以留意几天后的复习，偶尔请孩子在绘本或路牌上找找认识的字。

## 学习路径

| 阶段 | 新增单字 | 累计单字 | 可解锁词句 | 家庭活动 |
| --- | ---: | ---: | ---: | --- |
| 看图启蒙 | 49 | 49 | 31 | 边看小鱼边说“鱼”，再找“小鱼”。 |
| 生活识字 | 120 | 169 | 135 | 走进厨房找“米”，吃饭前说“洗手”。 |
| 幼小衔接 | 156 | 325 | 141 | 用认识的字说一句话，也可以画出来。 |
| 小学一二年级 | 1,275 | 1,600 | 169 | 在绘本中找共同的偏旁，用学过的字组词。 |
| 小学三四年级 | 900 | 2,500 | 122 | 观察“热胀冷缩”的例子，说说自己的“猜想”。 |
| 小学五六年级 | 500 | 3,000 | 37 | 读到“细雨绵绵”时，说说眼前浮现的画面。 |

这是按熟悉程度前进的家庭识字活动。阶段名用来整理内容，学前没有识字量考核。示例里的亲子对话、找实物、观察和阅读由家长陪同进行。设备提供字词听读、辨认、笔顺演示和复习，不评定书写、朗读或阅读理解水平。插图只覆盖部分启蒙字。后续有些字很难画出来，可以借助家长端的例词讲它在句子里的意思。

课程参考[《3～6岁儿童学习与发展指南》语言领域](https://www.moe.gov.cn/jyb_xwfb/xw_zt/moe_357/jyzt_2015nztzl/xueqianjiaoyu/yaowen/202104/W020210820338905908083.pdf#page=23)和[《义务教育语文课程标准（2022年版）》识字与写字要求及附录](https://www.moe.gov.cn/srcsite/A26/s8001/202204/W020220420582344386456.pdf#page=27)。从[《通用规范汉字表》一级字表电子转录](https://github.com/shengdoushi/common-standard-chinese-characters-table/blob/master/level-1.txt)中选字，自编主题、顺序和例子。课程与课标的原表、教材各册字表并不一一对应。

## 课程资产

运行时只需要 Python 标准库及同目录的 `lesson_assets/`。开机离线包的九个字依次为“鱼山小兔猫水日月鸟”。工作台按历史选出下一组，词句要求组成字都已有独立作答记录。参考 [learning.py](learning.py) 和 [设备同步说明](../../components/app_link/README.md)。

- `course.tsv` 每行含一个学习条目、阶段、主题和示例，使用制表符分隔。条目最多四个简体字，先列单字，再列完全由已列单字组成的词句。每个条目也是学习记录的标识，修正例子或拼音时保留原标识。
- `readings.tsv` 记录每个条目的普通话读音。拼音用数字声调，5 表示轻声。词语按语境处理多音字及部分变调，如“快乐”和“音乐”。读音用于声音索引与同音干扰项排除，设备没有拼音拼读考核。单字以一种常用读音为主。音表由 [pypinyin 0.55.0](https://github.com/mozillazg/python-pinyin) 辅助标注，并按例词调整。后续遇到多音字或变调错误，可改这一行，重做声音并试听。
- `medians.tsv` 是独立的笔画中线数据，改编自 [Hanzi Writer Data 2.0.1](https://github.com/chanind/hanzi-writer-data) 及 [Make Me a Hanzi](https://github.com/skishore/makemeahanzi)。Copyright © 1999 Arphic Technology Co., Ltd. 原许可及再分发条件见 [ARPHICPL.TXT](lesson_assets/ARPHICPL.TXT)。2026-12-31 提取选字中线，将每点转换为左上原点的 8 位坐标，保留笔序。修改后的中线数据沿用 Arphic Public License，随同本文件和转换代码提供。与标准楷书描红有所差异。以“鱼”为例，对照[《通用规范汉字笔顺规范》](https://www.fjbu.edu.cn/tpz/pdf/2022090902.pdf)核对了起笔与八笔次序。全部字的结构经过自动检查，未逐字人工审定。
- `voice.zip` 是声音素材库，以带调拼音串为索引，共 1,685 段 8 kHz 单声道 G.711 μ-law。当前固定提示和字词录音使用 [Piper 超文（普通话）](https://huggingface.co/rhasspy/piper-voices/tree/main/zh/zh_CN/chaowen/medium)在本地合成，内置首批九字与工作台逐字节比对。[模型卡](https://huggingface.co/rhasspy/piper-voices/raw/main/zh/zh_CN/chaowen/medium/MODEL_CARD)标明训练数据集为 CC0。正式素材不含儿童录音或设备信息。尚未逐条听审所有合成片段。

## 重制与验证

公开版的默认路径是[一键离线生成器](../VOICES.zh-CN.md)。它会同步重建实验室提示、开机示例、识字首包和 Studio 字词库。

### 可选的私人语音包

[tools/reading/make_audio.py](../reading/make_audio.py) 仅用于自备豆包音色的私人版本。详见[首包、全课程与读音核验流程](../reading/README.zh-CN.md)。默认只读取缓存并写入暂存目录，缺失时中止。合成按量计费，须先得到授权，显式开启并限制数量。旧资源在审核和换包前继续工作，无需在 NAS 上准备合成模型。

在 `projects/babybox/tools/studio` 下可先做离线清点与测试。

```sh
python3 ../reading/make_audio.py --plan
python3 ../reading/make_audio.py --course --plan
python3 -B -m unittest -v test_lessons test_learning.LearningTest
```

`lessons.pack` 在运行时继续读取 `lesson_assets/voice.zip`，两代资源共用读音索引和 HZ01 格式。首批暂存的库只替换九个读音，其余从当前正式库继承，全量暂存的库完全来自小特缓存。只有部署经审核的语音库后，家庭工作台下发的题包才会随之变化。

### 单独重制笔画中线与原始 Piper 库

以下流程仅用于重制中线数据或复现早期语音。脚本默认只制作中线，`--legacy-piper` 才运行历史模型。两种产物都输出到 `../../build-local/reading/legacy/`，不覆盖正式工作台资源。只制作中线时只需下面第 2 步和第 4 步中的首条命令。

1. 在隔离环境准备 NumPy、SciPy 和 ONNX Runtime。当前制作环境版本分别为 2.3.5、1.18.0 和 1.27.0。
2. 把 [Hanzi Writer Data 2.0.1](https://registry.npmjs.org/hanzi-writer-data/-/hanzi-writer-data-2.0.1.tgz) 下载到 `../../build-tests/literacy-materials/`，核对 SHA-256 `72baf3d82b114e60d6e40ea05f24d2262a05cd39d544e2f322ba2fceb7beff15` 后解包，得到 `package/鱼.json` 等文件。
3. 从上面的 Piper 模型目录下载 `zh_CN-chaowen-medium.onnx` 和 `zh_CN-chaowen-medium.onnx.json`，在同一材料目录分别保存为 `chaowen.onnx` 和 `model.json`。脚本读取前会核对这两个文件的 SHA-256。
4. 运行以下命令。TTS 输出可能有细微变化，合成失败的音节需单独复查。首批音频或通用提示有变化时，重新生成内置包并核对设备分区容量。

```sh
python3 make_lessons.py ../../build-tests/literacy-materials
python3 make_lessons.py ../../build-tests/literacy-materials --legacy-piper
python3 -m unittest -v test_lessons test_learning
```

`test_lessons` 按设备格式逐条读取全表，检查汉字与词句的先后关系、笔画数量与坐标长度、读音和音频有效性、复习标记、首包顺序及无效输入。语音内容和笔顺教学准确性仍须人工抽检。
