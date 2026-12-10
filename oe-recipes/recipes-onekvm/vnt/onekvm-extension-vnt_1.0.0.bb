SUMMARY = "OneKVM VNT virtual LAN service extension"
HOMEPAGE = "https://github.com/vnt-dev/vnt"
LICENSE = "GPL-3.0-only & Apache-2.0"
ONEKVM_EXTENSION_SOURCE ?= "${UNPACKDIR}/extension"
ONEKVM_EXTENSION_SOURCE_REV ?= "${ONEKVM_COMPONENT_SRCREV}"
do_compile[vardeps] += "ONEKVM_EXTENSION_SOURCE_REV"
LIC_FILES_CHKSUM = "\
    file://${ONEKVM_EXTENSION_SOURCE}/LICENSE;md5=1ebbd3e34237af26da5dc08a4e440464 \
    file://LICENSE;md5=7fe566b56756faba170bea864791e790 \
"
PR = "r5"

ONEKVM_COMPONENT_GIT_URI ??= "git://github.com/onekvm/onekvm-extension-vnt.git;protocol=https;branch=main"
ONEKVM_COMPONENT_SRCREV ??= ""
SRC_URI = "\
    ${ONEKVM_COMPONENT_GIT_URI};name=extension;destsuffix=extension \
    git://github.com/vnt-dev/vnt.git;protocol=https;nobranch=1;name=vnt;destsuffix=vnt \
    file://0001-Resolve-STUN-servers-without-blocking-Tokio.patch \
    file://0001-time-0.3.29-rustc-1.80-e0282.patch;apply=no \
    file://trim-workspace.py \
"
SRCREV_FORMAT = "extension_vnt"
SRCREV_extension = "${ONEKVM_COMPONENT_SRCREV}"
SRCREV_vnt = "cff68aafaea19a8421adb1bac1d42a24059130db"
S = "${UNPACKDIR}/vnt"

inherit cargo onekvm-extension

python cargo_common_do_patch_paths() {
    return
}

CARGO_DISABLE_BITBAKE_VENDORING = "1"
export RUSTC_BOOTSTRAP = "1"
CARGO_BUILD_FLAGS:remove = "--offline --frozen"
CARGO_BUILD_FLAGS:append = " --ignore-rust-version --bin vnt2_cli --bin vnt2_ctrl --features vnt-ipc"
do_compile[network] = "1"
do_configure[network] = "1"
do_compile[dirs] = "${B}"

DEPENDS += "json-c protobuf-native"
ONEKVM_EXTENSION_ID = "vnt"
ONEKVM_EXTENSION_API_VERSION = "2"
ONEKVM_EXTENSION_MANIFEST_TEMPLATE = "${ONEKVM_EXTENSION_SOURCE}/manifest.json.in"

PACKAGES = "${PN}-dbg vnt ${PN}"
FILES:${PN} = "\
    ${ONEKVM_EXTENSION_ROOT}/bin/onekvm-vnt-controller \
    ${ONEKVM_EXTENSION_ROOT}/manifest.json \
    ${ONEKVM_EXTENSION_ROOT}/web \
"
FILES:vnt = "\
    ${bindir}/vnt2_cli \
    ${bindir}/vnt2_ctrl \
"
RDEPENDS:${PN} += "vnt (= ${EXTENDPKGV}) onekvm-kernel-module-tun onekvm-extension-dedicated-account"
RREPLACES:vnt += "${PN}-runtime (<= 1.0.0-r0)"
RCONFLICTS:vnt += "${PN}-runtime (<= 1.0.0-r0)"
INSANE_SKIP:${PN} += "already-stripped"
INSANE_SKIP:vnt += "already-stripped"
INSANE_SKIP:${PN}-dbg += "buildpaths"

do_configure:prepend() {
    python3 ${UNPACKDIR}/trim-workspace.py ${S}/Cargo.toml
}

do_compile:prepend() {
    export RUSTC_BOOTSTRAP=1
    rm -f ${S}/rust-toolchain.toml
    oe_cargo_fix_env
    cargo fetch --target ${RUST_HOST_SYS} --manifest-path=${CARGO_MANIFEST_PATH} || true

    time_parse="${CARGO_HOME}/bitbake/time-0.3.29/src/format_description/parse/mod.rs"
    if grep -q 'collect::<Result<Box<_>, _>>' "$time_parse" 2>/dev/null; then
        patch -p1 -d "${CARGO_HOME}/bitbake/time-0.3.29" \
            < "${UNPACKDIR}/0001-time-0.3.29-rustc-1.80-e0282.patch"
    fi

    install -d ${B}/bin
    ${CXX} ${CXXFLAGS} -I${STAGING_INCDIR} \
        ${ONEKVM_EXTENSION_SOURCE}/src/main.cpp ${STAGING_LIBDIR}/libjson-c.a -lm ${LDFLAGS} \
        -o ${B}/bin/onekvm-vnt-controller
}

do_install() {
    oe_runmake -C ${ONEKVM_EXTENSION_SOURCE} install \
        CONTROLLER_BINARY=${B}/bin/onekvm-vnt-controller \
        RUNTIME_BINARY=${B}/target/${RUST_HOST_SYS}/${BUILD_DIR}/vnt2_cli \
        CLI_BINARY=${B}/target/${RUST_HOST_SYS}/${BUILD_DIR}/vnt2_ctrl \
        DESTDIR=${D} PREFIX=${ONEKVM_EXTENSION_ROOT} BINDIR=${bindir} \
        VERSION=${PV} ARCH=${TARGET_ARCH}
}
