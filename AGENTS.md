# Agent 工作约定

先读 README.md、docs/开发交接.md、docs/构建与发布.md、CHANGELOG.md 和 DX-LOSEHU133-说明.md，再修改。文档是交接记录，不替代检查当前源码与用户新要求。

## 范围与约束

- 非官方 LOSEHU 0.13.3 衍生版；上游基础 d4e88bc7de9c87e9b6305ab5beead6b3c346c439。默认开发分支 dx133，不是 main。
- 老款 UV-K5、原容量8KiB EEPROM、不扩容、不改硬件。无频谱，保留FM广播收音机和其他普通133功能。
- RAW仅手动进入、实体PTT发射；不得削弱频率、电池、串口、遇忙、超时及非法状态拒发保护。学习页强制LOW、约10秒；保存频道保留原TOT。
- CRC只检测偶然损坏，不是认证或掉电原子事务。不得声称破解加密或普遍兼容。
- 保留上游版权与第三方许可；修改已有文件时保留并更新修改声明。README明确ChatGPT辅助开发、DoraIX提出需求并实测，不暗示OpenAI背书。
- app/menu.c包含非UTF-8注释及CRLF，不要全文件转码或格式化。避免与任务无关的大范围改动。
- 不上传EEPROM、校准、凭据、完整聊天、编译器、分析ELF或其他个人文件。

## 验证与权限

- 使用 sh build-dx.sh；绝不能运行上游 make all（会尝试刷机）。构建、刷机、提交、推送、创建Release是不同操作，按用户授权执行。
- python3 tests/run-tests.py 运行七组普通及ASan/UBSan测试；先 mkdir -p /tmp/opencode。需要本机GCC支持-std=c2x及sanitizer。
- 构建后 tests/verify-package.py 会校验封装和配置。不要仅因APP_RunSpectrum符号缺失就断言没有频谱，LTO可能内联。
- 先看git status，保护用户已有修改。禁止无授权reset、批量删除或覆盖未提交文件。
- 修改后更新CHANGELOG、交接记录、已验证/未验证项目；明确列出未运行的测试。不能把旧日志当成新版本测试。
- 继承的GitHub Actions保持关闭，审核后经用户同意才启用；不要为本任务创建上游PR。

## 接续

每次交接记录当前分支/提交、变更摘要、构建环境、测试、用户真机原话摘要、已知限制和下一步。不要依赖本地绝对路径或上一轮私有聊天。
