# DSH SSH 服务

在 DeepSeek Harness 右侧栏管理 SSH 主机。可以从远程项目目录直接开始聊天，也可以在一个聊天里管理多台服务器，或回到仍在运行的 tmux 会话。

[English](https://github.com/Laivikto/dsh-ssh-servers/blob/main/README.md) · [npm](https://www.npmjs.com/package/@laivikto/dsh-ssh-servers) · [版本发布](https://github.com/Laivikto/dsh-ssh-servers/releases) · [反馈问题](https://github.com/Laivikto/dsh-ssh-servers/issues)

## 2.3.0 新功能

| 你想做什么 | 从哪里开始 |
| --- | --- |
| 把已有 SSH 主机导入 DSH | 打开「配置备份与恢复 → 从 ~/.ssh/config 导入」，预览并勾选需要的主机。 |
| 直接在远端项目目录里开始聊天 | 用私钥连接主机，在「远程文件」进入项目目录，点击「在此目录开始聊天」。 |
| 回到还在运行的终端任务 | 在已安装 tmux 的主机上，打开「主机管理 → 打开或恢复 tmux 终端」。 |

## 安装与连接

在 DSH Desktop 打开「设置 → 插件 → 添加插件」，输入 `@laivikto/dsh-ssh-servers`，安装完成后重启 DSH。也可以通过 DSH 命令行安装。

```bash
dsh plugin add @laivikto/dsh-ssh-servers
```

有多个配置档时，可在 `plugin` 前加 `--profile desktop`，把 `desktop` 换成实际的配置档名称。升级时使用插件管理器或运行 `dsh plugin update`，然后重启 DSH。侧栏底部可核对实际加载的前端和后端版本。

插件声明的最低版本为 DSH `0.2.2-rc.1` 和 Node.js `22.13.0`，本机 OpenSSH 客户端需要 7.6 或更高版本。Windows 和 macOS 的 DSH Desktop 可通过文件选择器定位私钥。

1. 点聊天工具栏的「SSH」图标，添加主机，填写地址、端口和用户名，再选择本地私钥或密码认证。
2. 选择主机密钥校验方式并连接。卡片会显示连接状态，并把巡检提示词复制到剪贴板。
3. 准备好后点「打开新聊天」。要继续已有聊天，先回到该聊天，再点「在原聊天中重连」。

## 管理服务器

### 导入 OpenSSH 配置

插件读取当前用户的 `~/.ssh/config`，Windows 上对应 `%USERPROFILE%\.ssh\config`。支持具名 `Host`、匹配这些别名的通配规则，以及 `HostName`、`Port`、`User` 和单个 `IdentityFile`。预览会标出依赖 `ProxyJump`、`Include` 等未支持选项的别名，含 `Match` 条件的配置也需要手动添加。导入后可补填私钥路径或改用密码。导入默认采用严格校验，源配置明确选择 `accept-new` 时会沿用该策略。

### 回到项目或终端

项目聊天顶部的 SSH 按钮会显示主机名和起始路径，在同一聊天重连时会再次进入该目录。手动切换目录后，按钮继续显示项目起始路径。

tmux 入口会为该主机配置创建或附加命名会话。按 `Ctrl+B`，松开后再按 `D` 即可分离。只要远端会话仍在运行，就能从同一配置重新进入。tmux 终端供手动输入，聊天工具可以读取输出。需要通过聊天执行命令时，使用普通 SSH 或项目聊天。同一主机配置的新连接成功后会替换原连接。

### 在同一聊天管理多台主机

勾选至少两台主机即可打开共享聊天。常用选择可保存为服务器组合，之后可回到该组合的上次聊天。共享聊天可以查看在线数量、重连离线主机，并对比在线且使用密钥认证的 Linux 主机巡检快照。执行命令时，确认框会显示目标主机。

### 浏览文件和巡检

| 功能 | 可以做什么 |
| --- | --- |
| 远程文件 | 通过独立 SSH 通道浏览、预览和下载，可收藏常用目录。256 KiB 内的 UTF-8 文件可与本地文件或同一台主机上的文件对比。 |
| SFTP 上传 | 上传前检查目标，逐个确认文件，可改名或确认覆盖。单文件最多 32 MB，每批最多 20 个。 |
| Linux 巡检 | 采集磁盘、内存、负载、systemd 服务或定时器状态，可选本机 HTTP 探测与 JSON 检查，并复制诊断摘要。 |
| 资源趋势 | 按主机手动开启，可选 5 秒、10 秒、30 秒、1 分钟或 5 分钟。SSH 在线且侧栏打开时采样，最多保留最近 24 小时。 |
| 主机管理 | 搜索、分组和置顶主机，备份配置与收藏，查看近期操作记录，并恢复右栏宽度。 |

远程文件、传输和巡检使用密钥认证。若私钥有口令，先将其加入 `ssh-agent`。上传还需要本机 OpenSSH `sftp` 客户端、远端 SFTP 子系统和目标目录的写入权限。

## 凭据与权限

- 密码和私钥口令保存在本机 DSH 凭据库，私钥文件由系统 OpenSSH 读取。配置备份保存主机资料和收藏，换设备时需要重新设置凭据。
- 严格校验依赖本机 `known_hosts` 中已验证的记录。选择首次自动信任时，请先确认服务器指纹。面板默认打码显示 IPv4 和 IPv6 地址。
- 通过插件发送的聊天命令逐条确认。只读模式会拦截插件上传和聊天命令。聊天中的其他工具遵循 DSH 自身的权限设置。
- 遇到交互式认证时请在终端完成。手动输入接管终端后，如果要继续用聊天执行命令，请从面板重连。

## 开发与反馈

```bash
npm run check
npm test
node scripts/check-pack.mjs
```

实时 API 测试需要 DSH 正在运行且已加载插件。历史版本见[更新日志](https://github.com/Laivikto/dsh-ssh-servers/blob/main/CHANGELOG.md)。项目采用 [MIT 许可](https://github.com/Laivikto/dsh-ssh-servers/blob/main/LICENSE)。
