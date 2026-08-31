# OneKVM VNT 扩展

[English](README.md) | 简体中文

通过 [VNT](https://github.com/vnt-dev/vnt) 把 OneKVM 加入虚拟局域网，而不把
`vnt2_cli` 放进基础镜像。本仓库只包含生命周期控制器和设置页面；上游二进制由
`onekvm-distro` 的 OpenEmbedded 配方打包。

> **构建说明：** 正式软件包由 `onekvm-distro` 中的 OE 配方构建；本仓库不提供
> 独立的正式构建流程。

## 功能

- 用相同的组网编号和服务端加入 VNT 网络
- 可选端到端密码（ChaCha20-Poly1305）；密码写入私有配置文件，不会出现在进程参数里
- 支持 TUN（默认）、TAP 或无网卡模式
- 可选静态虚拟 IPv4，否则由服务端分配

本扩展只做客户端，不提供 VNT 服务端（`vnts`）。

## 安装与启用

```sh
onekvm-plugin-manager enable vnt
onekvm-plugin-manager disable vnt
```

NanoKVM 的 `extension_memory_budget` 是 64M。启用 VNT（32M）时，请先关掉容器
或 RustDesk 等占用较大的插件。

## 许可证

GNU General Public License v3.0，见 [`LICENSE`](LICENSE)。随包提供的 VNT
继续使用上游 Apache-2.0 许可证。
