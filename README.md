# Cay

用 C 语言写的轻量 AUR 助手，只依赖 `libcurl` 和 `libgit2`，没有运行时脚本依赖。

## 功能

- `-Ss` 搜索 AUR（显示版本、投票、热度、描述）
- `-Si` 查看 AUR 详情，支持一次查询多个包
- `-S` 安装/重装（重新拉取 PKGBUILD，构建前显示 PKGBUILD 或与上次的差异）
- `-Syu` 升级所有已安装的 AUR 包，`--dry-run` 可先预览
- `-G` 只下载 PKGBUILD 到当前目录
- `-R` 卸载（通过 `sudo pacman -Rns`）
- `-Q` 列出本机的外来（AUR/手动安装）包
- `-Sc` 清空构建缓存

### 选项

| 选项 | 说明 |
| --- | --- |
| `--noconfirm` | 不询问确认（同时传给 makepkg/pacman） |
| `--no-review` | 构建前不显示 PKGBUILD / diff |
| `--dry-run` | 只显示将要做什么 |
| `-h`, `--help` | 帮助 |
| `-V`, `--version` | 版本 |

## 依赖

- Arch Linux（`pacman`、`makepkg`）
- `libcurl`、`libgit2`、`gcc`、`make`

```bash
sudo pacman -S base-devel curl libgit2
```

## 构建与安装

```bash
make
sudo make install     # 安装到 /opt/cay/cay
export PATH="/opt/cay:$PATH"
```

或者使用安装脚本（会自动写入全局 PATH）：

```bash
./install.sh
```

卸载：

```bash
sudo ./uninstall.sh
```

## 用法

```bash
cay -Ss yay              # 搜索
cay -Si yay paru         # 查看详情
cay -S yay               # 安装/重装
cay -Syu                 # 升级全部 AUR 包
cay -Syu --dry-run       # 只看哪些包可以升级
cay -G yay               # 只下载 PKGBUILD 到 ./yay
cay -R yay               # 卸载
cay -Q                   # 列出外来包
cay -Sc                  # 清理缓存
```

## 环境变量

| 变量 | 默认值 | 说明 |
| --- | --- | --- |
| `CAY_CACHE` | `$XDG_CACHE_HOME/cay` 或 `~/.cache/cay` | 构建目录 |
| `CAY_AUR_URL` | `https://aur.archlinux.org` | AUR 地址（测试用） |
| `NO_COLOR` | 未设置 | 设置后关闭彩色输出 |

## 行为说明

- 包不再克隆到当前目录，而是放到 `~/.cache/cay/<包名>`；需要 PKGBUILD 时用 `-G`。
- 每次安装/升级都会重新克隆，避免使用过期的 PKGBUILD。
- 新包构建前会打印 PKGBUILD；升级时打印 PKGBUILD / .install 与缓存版本的 diff（忽略 src、pkg 等构建产物）。
  `--noconfirm` 或 `--no-review` 可跳过审阅，适合脚本。
- 不会以 root 运行（`makepkg` 本身也禁止 root）。
- 搜索/信息请求带 User-Agent，能正确识别 AUR 的反爬页面并以错误退出，而不是显示 0 条结果。

## 已知限制

- 不自动安装 AUR 依赖：`makepkg -s` 只会安装官方仓库里的依赖。遇到 AUR 依赖需要先用 cay 安装。
- 版本比较使用字符串比较，VCS 包（`-git` 等）每次都会提示升级。
- `-Syu` 以 `pacman -Qm` 的包名匹配 AUR；split/`-debug` 包没有独立 AUR 条目时会被跳过。
- 不做签名/哈希之外的额外校验，PKGBUILD 仍由你自己审阅。

## 测试

```bash
make test
```

测试使用 `tests/mock_aur.py` 模拟 AUR RPC，不需要联网，也不会安装任何软件包。

## License

MIT
