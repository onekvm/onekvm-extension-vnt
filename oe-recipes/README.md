# OpenEmbedded layer

This layer packages the VNT extension for OneKVM. The integrating distro must
set `ONEKVM_COMPONENT_SRCREV`; the VNT upstream revision remains independently
pinned. The layer supports `wrynose` and depends on `onekvm`.

The pinned upstream runtime is 2.0.11. Its version is independent of the
extension package version.
The old let-guard compatibility patch is no longer needed with this
upstream revision and the distro Rust compiler.
