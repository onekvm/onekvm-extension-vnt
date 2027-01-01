#!/bin/sh
set -eu

binary=$1
test_root=${TMPDIR:-/tmp}/onekvm-vnt-controller-$$
trap 'rm -rf "$test_root"' EXIT HUP INT TERM
mkdir -p "$test_root/config" "$test_root/data" "$test_root/sockets"
printf '%s\n' '{"service_enabled":true,"network_code":"","password":"","server":"101.35.230.139:6660","device_name":"onekvm","device_mode":"tun","ip":""}' >"$test_root/config/config.json"

# A pre-existing device ID must be usable without any write broker.
printf '%s\n' 'stored-device' >"$test_root/data/device-id"
chmod 0600 "$test_root/data/device-id"

run_controller() {
    ONEKVM_EXTENSION_CONFIG="$test_root/config" \
    ONEKVM_EXTENSION_DATA="$test_root/data" \
    ONEKVM_EXTENSION_SOCKET="$test_root/sockets" \
        "$binary" --controller
}

enable_output=$(printf '%s' '{"event":"enable","extension_id":"vnt","enabled":true}' | run_controller)
printf '%s' "$enable_output" | grep -q '"type":"remove_all"'

printf '%s\n' '{"service_enabled":true,"network_code":"example-net","password":"secret","server":"tcp://127.0.0.1:6660","device_name":"onekvm","device_mode":"tun","ip":""}' >"$test_root/config/config.json"
enable_output=$(printf '%s' '{"event":"enable","extension_id":"vnt","enabled":true}' | run_controller)
printf '%s' "$enable_output" | grep -q '"type":"ensure"'
printf '%s' "$enable_output" | grep -q '"name":"vnt_cli"'

change_output=$(printf '%s' '{"event":"config_changed","extension_id":"vnt","enabled":true}' | run_controller)
printf '%s' "$change_output" | grep -q '"type":"remove_all"'
printf '%s' "$change_output" | grep -q '"type":"ensure"'

disable_output=$(printf '%s' '{"event":"disable","extension_id":"vnt","enabled":false}' | run_controller)
printf '%s' "$disable_output" | grep -q '"type":"remove_all"'

status_output=$(printf '%s' '{"event":"invoke","extension_id":"vnt","enabled":true,"method":"status","request":null}' | run_controller)
printf '%s' "$status_output" | grep -q '"ready":true'
printf '%s' "$status_output" | grep -q '"networkCode":"example-net"'

printf '%s\n' '{"service_enabled":true,"network_code":"0123456789abcdef0123456789abcdefX","password":"secret","server":"tcp://127.0.0.1:6660","device_name":"onekvm","device_mode":"tun","ip":""}' >"$test_root/config/config.json"
if printf '%s' '{"event":"enable","extension_id":"vnt","enabled":true}' | run_controller; then
    echo 'expected invalid 33-byte network_code to fail' >&2
    exit 1
fi
printf '%s\n' '{"service_enabled":true,"network_code":"example-net","password":"secret","server":"tcp://127.0.0.1:6660","device_name":"onekvm","device_mode":"tun","ip":""}' >"$test_root/config/config.json"

if ONEKVM_EXTENSION_CONFIG="$test_root/config" "$binary" --health; then
  echo "configured service reported healthy without a client" >&2
  exit 1
fi

mkdir -p "$test_root/bin"
cp "$binary" "$test_root/bin/onekvm-vnt-controller"
cat >"$test_root/bin/vnt2_cli" <<'EOF'
#!/bin/sh
printf '%s\n' "$@" >"$ONEKVM_EXTENSION_DATA/vnt-arguments"
EOF
chmod 0755 "$test_root/bin/vnt2_cli"
ONEKVM_EXTENSION_CONFIG="$test_root/config" \
ONEKVM_EXTENSION_DATA="$test_root/data" \
ONEKVM_EXTENSION_SOCKET="$test_root/sockets" \
ONEKVM_VNT2_CLI="$test_root/bin/vnt2_cli" \
    "$test_root/bin/onekvm-vnt-controller" --run
grep -Fxq -- "--conf" "$test_root/data/vnt-arguments"
grep -q 'network_code = "example-net"' "$test_root/sockets/generated/vnt.toml"
grep -q 'server = \["tcp://127.0.0.1:6660"\]' "$test_root/sockets/generated/vnt.toml"
grep -q 'password = "secret"' "$test_root/sockets/generated/vnt.toml"
grep -vq -- 'secret' "$test_root/data/vnt-arguments"
[ "$(stat -c '%a' "$test_root/sockets/generated/vnt.toml")" = 600 ]
grep -q 'stored-device' "$test_root/sockets/generated/vnt.toml"
[ "$(cat "$test_root/data/device-id")" = stored-device ]
[ ! -e "$test_root/data/vnt.toml" ]
