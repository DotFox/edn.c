#!/bin/sh
# End-to-end check of `make install` / `make uninstall`:
#   - staged install (DESTDIR) produces lib, shared lib, header and edn.pc
#   - a consumer built only with pkg-config flags (no -DEDN_ENABLE_*) agrees with
#     the library on edn_type_t values, linked both statically and dynamically
#   - the installed header exposes exactly the features the library was built with
#   - edn.pc and EDN_VERSION in the installed header carry the same version
#   - on macOS the installed dylib records its absolute install name
#   - uninstall removes everything it installed
#
# Usage: test/install_check.sh [make variables...]
#   e.g. test/install_check.sh ALL=1 CC=clang
set -eu

cd "$(dirname "$0")/.."

MAKE=${MAKE:-make}
CONSUMER_CC=${CC:-cc}
EXPECT_CLOJURE=0
for arg in "$@"; do
    case $arg in
        CC=*) CONSUMER_CC=${arg#CC=} ;;
        ALL=1 | CLOJURE_EXTENSION=1) EXPECT_CLOJURE=1 ;;
    esac
done

fail() {
    echo "install_check: FAIL: $*" >&2
    exit 1
}

command -v pkg-config >/dev/null 2>&1 || fail "pkg-config is required"

PREFIX=/opt/edn-install-check
STAGE=$(mktemp -d)
trap 'rm -rf "$STAGE"' EXIT
ROOT=$STAGE$PREFIX

case $(uname -s) in
    Darwin) SHARED=libedn.dylib LIBPATH_VAR=DYLD_LIBRARY_PATH ;;
    *) SHARED=libedn.so LIBPATH_VAR=LD_LIBRARY_PATH ;;
esac

echo "== make $* install (DESTDIR=$STAGE PREFIX=$PREFIX)"
# RST2MAN=false: installing must not regenerate man pages.
$MAKE "$@" PREFIX="$PREFIX" DESTDIR="$STAGE" RST2MAN=false install

for f in lib/libedn.a "lib/$SHARED" include/edn.h lib/pkgconfig/edn.pc; do
    test -f "$ROOT/$f" || fail "missing $PREFIX/$f"
done

for src in man/*.[0-9].rst; do
    page=$(basename "$src" .rst)
    installed=share/man/man${page##*.}/$page
    cmp -s "man/$page" "$ROOT/$installed" ||
        fail "$PREFIX/$installed is missing or differs from man/$page"
done

export PKG_CONFIG_PATH="$ROOT/lib/pkgconfig"
export PKG_CONFIG_SYSROOT_DIR="$STAGE"
pkg-config --exists edn || fail "pkg-config cannot resolve edn.pc"
CFLAGS_PC=$(pkg-config --cflags edn)
LIBS_PC=$(pkg-config --libs edn)
VERSION_PC=$(pkg-config --modversion edn)
echo "$VERSION_PC" | grep -Eq '^[0-9]+\.[0-9]+\.[0-9]+$' || fail "edn.pc has no usable version: '$VERSION_PC'"
LIBS_PRIVATE=$(sed -n 's/^Libs.private: *//p' "$ROOT/lib/pkgconfig/edn.pc")

cat >"$STAGE/consumer.c" <<'EOF'
#include <stdio.h>
#include <string.h>
#include <edn.h>

static int check(const char* src, edn_type_t want, const char* name)
{
    edn_result_t r = edn_read(src, strlen(src));
    int ok;
    if (r.error != EDN_OK) {
        printf("%s: parse error: %s\n", name, r.error_message);
        return 1;
    }
    ok = edn_type(r.value) == want;
    printf("%s: library=%d header=%d %s\n", name, (int) edn_type(r.value), (int) want,
           ok ? "ok" : "MISMATCH");
    edn_free(r.value);
    return !ok;
}

int main(void)
{
    int failed = 0;
    failed |= check("\\a", EDN_TYPE_CHARACTER, "character");
    failed |= check("\"s\"", EDN_TYPE_STRING, "string");
    failed |= check("{:a [1]}", EDN_TYPE_MAP, "map");
#ifdef EDN_ENABLE_CLOJURE_EXTENSION
    failed |= check("1/2", EDN_TYPE_RATIO, "ratio");
    puts("clojure=1");
#else
    puts("clojure=0");
#endif
    puts("version=" EDN_VERSION);
    return failed;
}
EOF

run_consumer() {
    label=$1
    shift
    echo "== $label consumer"
    out=$("$@") || {
        echo "$out"
        fail "$label consumer reported a mismatch"
    }
    echo "$out"
    echo "$out" | grep -qx "clojure=$EXPECT_CLOJURE" ||
        fail "$label: installed header feature flags do not match the build (expected clojure=$EXPECT_CLOJURE)"
    echo "$out" | grep -qx "version=$VERSION_PC" ||
        fail "$label: EDN_VERSION in the installed header does not match edn.pc ($VERSION_PC)"
}

# shellcheck disable=SC2086 # pkg-config output is intentionally word-split
"$CONSUMER_CC" -o "$STAGE/consumer_static" "$STAGE/consumer.c" $CFLAGS_PC \
    "$ROOT/lib/libedn.a" $LIBS_PRIVATE
run_consumer static "$STAGE/consumer_static"

# shellcheck disable=SC2086
"$CONSUMER_CC" -o "$STAGE/consumer_shared" "$STAGE/consumer.c" $CFLAGS_PC $LIBS_PC
run_consumer shared env "$LIBPATH_VAR=$ROOT/lib" "$STAGE/consumer_shared"

if [ "$(uname -s)" = Darwin ]; then
    echo "== macOS install name"
    id=$(otool -D "$ROOT/lib/$SHARED" | tail -n 1)
    [ "$id" = "$PREFIX/lib/$SHARED" ] || fail "install name is '$id', expected '$PREFIX/lib/$SHARED'"
    otool -L "$STAGE/consumer_shared" | grep -q "$PREFIX/lib/$SHARED" ||
        fail "consumer does not reference $PREFIX/lib/$SHARED"
    codesign -v "$ROOT/lib/$SHARED" || fail "installed dylib has an invalid code signature"
    echo "$id"
fi

echo "== make $* uninstall"
$MAKE "$@" PREFIX="$PREFIX" DESTDIR="$STAGE" uninstall
leftover=$(find "$ROOT" -type f)
[ -z "$leftover" ] || fail "uninstall left files behind: $leftover"

echo "install_check: OK"
