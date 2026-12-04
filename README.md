# metacube-rgb

Linux 下的玄派 创世魔方 MetaCube 顶部灯环控制工具，提供命令行工具和本地 Web 调色 UI。

支持常亮、呼吸、流光、关灯，以及 1–6 段颜色、亮度、转速、方向和颜色渐变，不依赖厂商的 Windows 软件。

> 目前仅在 **玄派 MetaCube 8845HS** 上验证。其他使用 Bitland MIFS 接口的机型可能兼容，但未测试。

![MetaCube 灯环 Web UI](docs/ui.png)

## 功能

- 读取灯环当前状态
- 常亮 / 呼吸 / 流光 / 关闭
- 1–6 段独立颜色
- 亮度、旋转速度、旋转方向、渐变开关
- 本地 Web UI：色环取色、分段编辑、滑条调节
- 所有设置直接写入硬件，无需常驻服务

## 工作原理

MetaCube 的灯环由 ACPI WMI 方法 `MIFS`（GUID `B60BFB48-3E5B-49E4-A0E9-8CFFE1B3434B`）控制，功能号为 15，每次收发一个 32 字节报文。

本仓库包含一个很小的内核模块 `mifs_raw`，把该 WMI 方法暴露为 `/dev/mifs`；命令行和 UI 通过写入 32 字节报文来控制灯环。完整报文格式见 [docs/PROTOCOL.md](docs/PROTOCOL.md)。

## 安装

依赖：

- Linux 内核头文件和编译工具（`gcc`、`make`）
- Python 3（仅使用标准库）

Debian / Ubuntu：

```bash
sudo apt install build-essential linux-headers-$(uname -r)
```

其他发行版安装对应的内核头文件、`gcc` 和 `make`；脚本使用的 `groupadd`、`usermod`、`udevadm` 都是系统自带工具。没有 udev 的环境（部分容器、嵌入式系统）不会自动套用权限规则，见[权限](#权限)。

编译并安装：

```bash
make
sudo bash install-root.sh
```

`make` 只把模块编译到 `build/`，不加载模块，也不修改设备权限；加载模块和配置 udev 都由 `install-root.sh` 完成。

`install-root.sh` 会：

- 安装 `mifs_raw.ko` 到 `/lib/modules/$(uname -r)/extra/`
- 设置开机自动加载 `/etc/modules-load.d/metacube-mifs.conf`
- 安装 udev 规则，创建 `metacube` 组并把安装用户加入，获得 `/dev/mifs` 访问权
- 安装 `/usr/local/bin/metacube-rgb` 和 `/usr/local/bin/metacube-rgb-ui`

验证：

```bash
metacube-rgb status
```

## 命令行

```text
metacube-rgb status                         读取当前状态
metacube-rgb color <RRGGBB | r g b>         设置第 1 段颜色
metacube-rgb zone <1-6> <RRGGBB>            设置任意一段颜色
metacube-rgb solid                          常亮
metacube-rgb breath                         呼吸
metacube-rgb flow [段数] [速度]              流光，段数 1-6，速度 0-10
metacube-rgb off                            关灯
metacube-rgb effect <0-5>                   直接写模式值
metacube-rgb extent <0-6>                   直接写颜色段数
metacube-rgb bright <0-255 | N%>            亮度
metacube-rgb speed <0-10>                   旋转速度
metacube-rgb dir <cw|ccw>                   旋转方向
metacube-rgb gradient <on|off>              颜色渐变
metacube-rgb cycle <0-11>                   循环色字段（厂商定义，效果未公开）
metacube-rgb raw <28 字节十六进制>          写入完整载荷，可连续或空格分隔
```

每条命令都会先读回当前状态，只修改指定字段再写回，因此可以逐条执行而不会丢失其他设置。

### 示例

```bash
# 青色常亮
metacube-rgb solid
metacube-rgb color 50dcfa

# 六段彩色流光
metacube-rgb flow 6 5
metacube-rgb zone 1 ff0000
metacube-rgb zone 2 ff9900
metacube-rgb zone 3 ffff00
metacube-rgb zone 4 00ff66
metacube-rgb zone 5 0066ff
metacube-rgb zone 6 9900ff
metacube-rgb gradient on

# 亮度 60%，逆时针
metacube-rgb bright 60%
metacube-rgb dir ccw

# 关灯
metacube-rgb off
```

### 模式说明

| 值 | 含义 |
| --- | --- |
| 2 | 呼吸 |
| 3 | 常亮 |
| 4 | 流光（旋转） |
| 5 | 关闭 |
| 0 / 1 | 固件保留值。实测 1 为关灯，0 为保持当前亮度；厂商界面不使用这两个值，`off` 命令使用 5 |

亮度字段为 0–255。厂商界面使用 0–10 的滑条并以 `值 × 26` 映射到该字节；官方 UI 只在常亮模式下显示亮度滑条，其他模式是否生效取决于固件。

## Web UI

```bash
metacube-rgb-ui            # 默认 http://127.0.0.1:8765
metacube-rgb-ui 9000       # 指定端口
```

界面功能：

- 色环取色，点选 1–6 号颜色段后拖动色环即可修改该段颜色
- 段数选择（1–6），常亮、呼吸、流光模式均可用
- 亮度、速度滑条
- 顺时针 / 逆时针切换
- 颜色渐变开关
- 关灯、读取当前状态、恢复默认

UI 默认只监听 `127.0.0.1`，不会暴露到网络。未安装 udev 规则时需要 root 运行。

## 权限

`/dev/mifs` 由内核模块创建，默认 `0600`。`install-root.sh` 会：

- 创建系统组 `metacube`，把执行安装的用户（`SUDO_USER`）加入；
- 通过 udev 规则把设备设为 `root:metacube`、`0660`，并保留 `TAG+="uaccess"`；
- 给当前会话加一条临时 ACL，安装后无需重新登录即可使用。

组权限不依赖图形会话，本地、SSH、远程桌面都有效；`uaccess` 只是本地 seat 活跃会话的额外补充。新登录会继承组权限。如果换成其他用户使用，把该用户也加入组：

```bash
sudo usermod -aG metacube <user>
```

手动复制 udev 规则、没有运行安装脚本时，需要先创建组，否则规则不会生效：

```bash
sudo groupadd --system metacube
```

这套权限只依赖 udev 和 `groupadd`/`usermod`，不依赖发行版预置的 `plugdev` 组，主流发行版都可以直接使用。`TAG+="uaccess"` 依赖 systemd-logind；没有 systemd 时组权限仍然有效。完全没有 udev 的环境可以手动授权，或用 root 运行：

```bash
sudo chgrp metacube /dev/mifs && sudo chmod 0660 /dev/mifs
```

## 故障排查

**`/dev/mifs` 不存在**

```bash
sudo modprobe mifs_raw
lsmod | grep mifs_raw
dmesg | tail
```

模块需要与当前内核版本匹配。升级内核后重新执行 `make && sudo bash install-root.sh`。

**`Permission denied`**

确认设备权限和组成员：

```bash
ls -l /dev/mifs          # 应为 crw-rw---- root metacube
id -nG | grep metacube
```

组不存在或用户不在组里：

```bash
sudo groupadd --system metacube    # 组不存在时
sudo usermod -aG metacube $USER
```

之后重新登录（或 `newgrp metacube`），再重新加载规则：

```bash
sudo udevadm control --reload-rules
sudo udevadm trigger --subsystem-match=misc
sudo udevadm settle
```

任何情况下都可以用 `sudo metacube-rgb ...` 临时绕过权限。

**模块无法加载**

若启用了 Secure Boot，未签名模块会被拒绝。需要签名模块或关闭 Secure Boot。`dmesg` 中会看到相关提示。

**写入后读回不一致**

固件可能对某些值做了钳制或映射，工具会打印 `readback differs` 警告，但操作通常仍然生效。

**恢复默认状态**

```bash
metacube-rgb raw 02 01 50 dc fa 00 00 00 30 ff 00 ff bb 00 22 66 ff 00 00 00 ff 02 00 00 00 00 00 00
```

或在 UI 中点击“恢复默认”。恢复后为呼吸模式、单段青色、亮度 255、速度 2。

## 卸载

```bash
sudo modprobe -r mifs_raw
sudo rm -f /lib/modules/$(uname -r)/extra/mifs_raw.ko \
           /etc/modules-load.d/metacube-mifs.conf \
           /etc/udev/rules.d/70-metacube-mifs.rules \
           /usr/local/bin/metacube-rgb \
           /usr/local/bin/metacube-rgb-ui
sudo depmod -a
sudo udevadm control --reload-rules
sudo groupdel metacube    # 可选，不再使用时删除
```

## 目录结构

```text
metacube-rgb/
├── metacube-rgb          # 命令行工具
├── metacube-rgb-ui       # 本地 Web UI
├── mifs_raw.c            # 内核模块：/dev/mifs
├── Makefile
├── build/                # make 输出，不入库
├── install-root.sh
├── 70-metacube-mifs.rules
└── docs/
    ├── PROTOCOL.md       # MIFS 报文格式
    └── ui.png            # Web UI 截图
```

## 说明

- 本项目只控制顶部灯环。键盘背光、风扇、性能模式等其他 MIFS 功能不在范围内。
- 内核模块提供的是原始 WMI 调用接口，请仅在可信的本地环境使用。
- 协议来自对厂商应用和 ACPI 表的逆向分析，固件升级后字段可能变化。

## License

- 用户态工具（`metacube-rgb`、`metacube-rgb-ui`、`install-root.sh`）：[MIT](LICENSE)
- 内核模块 [`mifs_raw.c`](mifs_raw.c)：GPL-2.0，与 Linux 内核保持一致
