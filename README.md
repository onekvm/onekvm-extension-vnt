# OneKVM VNT Extension

English | [简体中文](README.zh-CN.md)

Connect OneKVM to a [VNT](https://github.com/vnt-dev/vnt) virtual LAN without
adding `vnt2_cli` to the base image. This repository only contains the
lifecycle controller and settings page. OpenEmbedded in `onekvm-distro`
packages the upstream binaries.

> **Build note:** Release packages are built by the OpenEmbedded recipes in
> `onekvm-distro`; this repository does not provide a standalone release build.

## Features

- Joins a VNT network with a shared network code and server address
- Optional end-to-end password (`ChaCha20-Poly1305`); the password is written
  to a private config file and is never passed on the command line
- TUN (default), TAP, or no-NIC device modes
- Optional static virtual IPv4; otherwise the server assigns an address

This extension is a client only. It does not run the VNT server (`vnts`).

## Install and enable

```sh
onekvm-plugin-manager enable vnt
onekvm-plugin-manager disable vnt
```

NanoKVM `extension_memory_budget` is 64M. Enable VNT (32M) only when another
large plugin such as container or RustDesk is disabled.

## License

GNU General Public License v3.0, see [`LICENSE`](LICENSE). Upstream VNT keeps
its own Apache-2.0 license.
