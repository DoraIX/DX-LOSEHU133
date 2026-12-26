# DX LOSEHU133

**这是一个由 ChatGPT 开发的项目。**
ChatGPT 完成代码实现、移植、测试和文档。AI 参与不代表 OpenAI 对本项目背书或提供保证。上游代码及第三方组件仍归各自作者所有。

基于 [LOSEHU](https://github.com/losehu/uv-k5-firmware-custom) **0.13.3** 的非官方衍生固件，适用于老款 UV-K5、原容量 8 KiB EEPROM，无需硬件改装。

## 功能

- 原始23／24位数字亚音 RAW 学习、人工锁定、实体 PTT 试发。
- 保存到001～200频道，支持从 EEPROM 重载，不增加 EEPROM 容量。
- **移除频谱，保留 FM 广播收音机**及普通133其他功能。
- 保留原有频率、电池、串口、遇忙和超时保护；RAW 禁用自动发射和会覆盖亚音的头尾音。

## 下载和操作

在 [Releases](https://github.com/DoraIX/DX-LOSEHU133/releases) 下载 **DX-LOSEHU133.bin**，不要刷源码、ELF或未封装的 firmware.bin。

先备份自己的完整 EEPROM／校准数据和恢复固件。仅在获准使用的频率、功率及场景下发射。

1. 主界面 F/# → `*`，进入单频亚音搜索；再短按 F/# 进入 RAW。
2. 对端发射，出现 `MENU:LOCK` 后按 MENU 锁定；MENU 不发射。
3. 按住实体 PTT 试发，松键停止；学习页 LOW、约10秒限时。
4. MENU 选频道 → 上下选择 → MENU 确认 → MENU 实际保存。

完整说明见 [DX-LOSEHU133-说明.md](DX-LOSEHU133-说明.md)。普通写频软件尚未适配 RAW，写回频道／名称可能清除扩展；备份后再操作。

## 测试状态

- **2026-12-26：DoraIX 反馈已完成本版真机验证，基本功能没有问题。** 未逐项报告的功能不视为已验证；尤其不能把“基本功能正常”扩大为全部频段、掉电可靠性、所有设备特殊信令兼容或重启保存均已验收。
- 前期 LEARN1B 独立版本：用户曾反馈可与本组瓦力能／KD-C50“特殊信令”通联；不是普遍兼容保证。
- 七组主机测试及 ASan／UBSan通过，覆盖学习、存储、radio、驱动、音频隔离、扫描和 APP/SysTick 集成。源码包重建一致、补丁可应用；RAW关闭回归与上游普通133基线逐字节一致。
- 本功能不是密码学加密破解，不提供跨机型兼容承诺。CRC仅用于偶然损坏检测，不是认证，也不保证掉电写入原子性。

## 构建

再次开发前请先阅读 [AGENTS.md](AGENTS.md)、[开发交接](docs/开发交接.md)、[构建与发布](docs/构建与发布.md) 和 [修改记录](CHANGELOG.md)。这些文档用于让后续 Agent 从 GitHub 接续，不需要依赖此前聊天记录。

基础提交：`d4e88bc7de9c87e9b6305ab5beead6b3c346c439`。建议 ARM GNU 13.2.Rel1（GCC13.2.1），Python3和crcmod。

```sh
python3 -m pip install crcmod
PATH=/path/to/arm-gnu-toolchain/bin:$PATH PYTHON=python3 sh build-dx.sh
python3 tests/run-tests.py
```

`build-dx.sh`仅构建和验证。**不要运行上游 make all，它会尝试刷机。** 无自定义除法、printf或字体替代实现。继承的上游Actions默认关闭，未审核不启用。

## 来源和许可

主项目采用 [Apache-2.0](LICENSE)，第三方组件保留各自许可，见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。保留上游及其贡献者版权声明；修改文件有显式标记。上游介绍存于 [README.upstream.md](README.upstream.md)，其功能表并不代表本改版配置。

本仓库是非官方 Fork，与 LOSEHU、全盛、瓦力能及 OpenAI 无官方隶属关系。软件按现状提供，刷写、射频使用及合规责任由使用者承担。
