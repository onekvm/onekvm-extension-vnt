# OpenEmbedded layer

This layer packages the VNT extension for OneKVM. The integrating distro must
set `ONEKVM_COMPONENT_SRCREV`; the VNT upstream revision remains independently
pinned. The layer supports `wrynose` and depends on `onekvm`.
