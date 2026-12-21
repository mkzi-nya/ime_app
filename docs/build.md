# 构建与维护

本项目基于固定版本的上游 APK 与源码补丁构建，仓库不含反编译目录、Android SDK、签名及本地配置。上游源码与授权见 [NOTICE](../NOTICE.md)。

## 环境与构建

构建环境：macOS、JDK 21、Android SDK 34、Build Tools 35.0.0、NDK 27.2.12479018、Apktool 2.10.0、Git、Python 3、Bash、curl、unzip 及 C++17 编译器；运行测试需 Lua 5.3 或 5.4。

```bash
export JAVA_HOME="/Applications/Android Studio.app/Contents/jbr/Contents/Home"
export ANDROID_HOME="$HOME/Library/Android/sdk"
./build.sh
```

- 首次运行由 `scripts/bootstrap.py` 按 `scripts/deps.json` 下载并校验依赖（也可手动将同哈希文件放入 `build/deps/`）。
- 构建产物位于 `build/`，未签名包为 `build/aligned.apk`。
- 仅修改 Java、Lua、快符或直查表时可用 `./build.sh --fast`；修改资源、补丁、C++、词频或版本号需完整构建。
- 注：D8 提示 LuaJ 缺失 `javax.script` 接口属正常现象，运行不加载该接口。

## 签名与测试

设置 `SIGNING_STORE`（keystore 绝对路径）与环境变量 `SIGNING_PASSWORD` 后构建，输出签名包 `build/nya-1.2-arm64-v8a.apk`。完整构建可通过 `VERSION_CODE` 指定版本号（默认 `0`）。切勿将密钥或密码写入代码、Git 或日志。

```bash
export PATH="$JAVA_HOME/bin:$ANDROID_HOME/build-tools/35.0.0:$PATH"
bash tests/run.sh
apksigner verify --print-certs build/nya-1.2-arm64-v8a.apk
aapt dump xmltree build/nya-1.2-arm64-v8a.apk AndroidManifest.xml
```

## 目录结构

| 路径 | 职责 |
| --- | --- |
| `app/src` | Java 键盘绘制、手势、配置升级、脚本、上屏与撤回 |
| `app/res`、`patches` | 资源与 Fcitx5 事件接线（补丁基于指定 Apktool 解码结果） |
| `defaults` | 快符、指令脚本与默认配置 |
| `engine/pack` | 鹤仓直查表、仓五数据、表情、Rime 配置与 Lua 处理器 |
| `engine/native` | 仓五词频索引构建与 Android 原生检索 |
| `scripts` | 依赖校验、词频整合、版本覆写与 APK 组装 |
| `tests` | 通配符、短码、上屏规则、统计与大数回归测试 |

## 维护说明

- **升级上游**：更新下载链接与哈希并逐一移植补丁；`frontend.py` 会校验 arm64 前端候选数限制，不匹配则中止。
- **发版同步**：同步更新 `Defaults.VERSION`、资源版本号、Rime schema 与产物文件名。
- **字表规范**：统一使用 UTF-8 保存，勿用电子表格软件自动转换编码列。
