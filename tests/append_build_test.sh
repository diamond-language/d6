#!/usr/bin/env bash
# `d6 build --append`: the binary is a copy of d6 with the compiled program at the end of
# the file, made without a C compiler (docs/deployment.md, "How a binary is made"). The
# debug build links by default, so every build here asks for --append or --runtime.
set -euo pipefail

repo_dir="$(cd "$(dirname "$0")/.." && pwd)"
d6="$repo_dir/build/diamond"
test_dir="$(mktemp -d)"
trap 'rm -rf "$test_dir"' EXIT
cd "$test_dir"

fail() {
    echo "append build: $*" >&2
    exit 1
}

# No compiler and no make: both fail loudly if anything tries to run them.
mkdir shim
for tool in cc gcc clang make ld; do
    printf '#!/bin/sh\necho "%s must not run" >&2\nexit 99\n' "$tool" > "shim/$tool"
    chmod +x "shim/$tool"
done
build() { PATH="$test_dir/shim:$PATH" "$d6" build "$@"; }

# Only Linux and FreeBSD append. Elsewhere (macOS) --append refuses and writes nothing.
case "$(uname -s)" in
Linux | FreeBSD) ;;
*)
    printf 'puts(1)\n' > one.d6
    set +e
    build one.d6 -o one --append 2> one.err
    status=$?
    set -e
    test "$status" -eq 64 || fail "--append on $(uname -s) exited $status, not 64"
    grep -q 'not supported on this platform' one.err || fail "unsupported: $(cat one.err)"
    test ! -e one || fail "--append on $(uname -s) wrote a binary"
    # --runtime can append to a Linux or FreeBSD d6 from here, but not to this d6 itself or
    # to an ELF file that isn't d6.
    printf '\177ELF not d6\n' > fake-elf
    for runtime in "$d6:is not a Linux or FreeBSD executable" \
        "fake-elf:is not a d6 that programs can be appended to"; do
        set +e
        build one.d6 -o one --runtime="${runtime%%:*}" 2> one.err
        status=$?
        set -e
        test "$status" -eq 74 || fail "--runtime=${runtime%%:*} exited $status, not 74"
        grep -qF "${runtime#*:}" one.err || fail "--runtime=${runtime%%:*}: $(cat one.err)"
        test ! -e one || fail "--runtime=${runtime%%:*} wrote a binary"
    done
    printf '%s\n' "append build: not supported on $(uname -s), refusals checked"
    exit 0
    ;;
esac

# A program that requires another file and embeds a third: none of them ship with it.
mkdir app
cat > app/helper.d6 <<'EOF'
def greet(name: String) -> String = "hello #{name}"
EOF
printf 'embedded text\n' > app/note.txt
cat > app/app.d6 <<'EOF'
require "./helper"
puts(greet("world"))
puts(File.embed("note.txt").strip())
puts(ARGV.inspect())
EOF
build app/app.d6 -o app-bin --append > build.log
grep -qx "d6: built 'app-bin'" build.log || fail "no 'built' line: $(cat build.log)"
test -x app-bin || fail "output is not executable"
mv app app-moved

# Every argument reaches ARGV, including the ones the d6 CLI would take for itself.
output="$(./app-bin -e --help -v --sandbox build x)"
expected='hello world
embedded text
["-e", "--help", "-v", "--sandbox", "build", "x"]'
test "$output" = "$expected" || fail "unexpected output: $output"

# It runs from another directory, through a symlink and from PATH.
mkdir elsewhere bin
ln -s "$test_dir/app-bin" bin/linked
(cd elsewhere && ../app-bin one | tail -n 1) | grep -qx '\["one"\]' || fail "run from another directory"
bin/linked two | tail -n 1 | grep -qx '\["two"\]' || fail "run through a symlink"
(cd elsewhere && PATH="$test_dir/bin:$PATH" linked three | tail -n 1) | grep -qx '\["three"\]' \
    || fail "run from PATH"

# A lone --version names the binary; with other arguments it goes to the program.
d6_version="$("$d6" --version | sed 's/^d6 \([^ ]*\).*/\1/')"
test "$(./app-bin --version)" = "app-bin (d6 $d6_version)" || fail "--version: $(./app-bin --version)"
./app-bin --version extra | tail -n 1 | grep -qx '\["--version", "extra"\]' || fail "--version with others"
build app-moved/app.d6 -o named --append --app-name=tool --app-version=1.2.3 > /dev/null
test "$(./named --version)" = "tool 1.2.3 (d6 $d6_version)" || fail "--app-name/--app-version"

# Exit statuses and environment behave as for a linked build.
printf 'raise "boom"\n' > fails.d6
build fails.d6 -o fails --append > /dev/null
set +e
./fails 2> fails.err
status=$?
set -e
test "$status" -eq 70 || fail "a raise exited $status, not 70"
grep -q boom fails.err || fail "a raise printed: $(cat fails.err)"
printf '6 * 7\n' > value.d6
build value.d6 -o value --append > /dev/null
test "$(DIAMOND_PRINT_RESULT=1 ./value)" = "42" || fail "DIAMOND_PRINT_RESULT"
test -z "$(./value)" || fail "printed a value without DIAMOND_PRINT_RESULT"

# Rebuilding replaces the file in one rename, so a running copy keeps its old one.
build app-moved/app.d6 -o app-bin --append > /dev/null
# Read all of the output: `| head -n 1` would close the pipe early, and d6 then exits 141,
# which pipefail reports as a failure when the other lines lose the race.
rebuilt_output="$(./app-bin)"
test "${rebuilt_output%%$'\n'*}" = 'hello world' || fail "rebuild over an existing binary"

# Stripping removes the appended program; the binary says so rather than acting as d6.
cp app-bin stripped
if command -v strip > /dev/null; then
    strip stripped
    set +e
    ./stripped -e 'puts(1)' > stripped.out 2> stripped.err
    status=$?
    set -e
    test "$status" -eq 74 || fail "a stripped binary exited $status, not 74"
    test ! -s stripped.out || fail "a stripped binary ran: $(cat stripped.out)"
    grep -q 'stripping the binary removes it' stripped.err || fail "stripped: $(cat stripped.err)"
fi

# A damaged trailer is refused the same way.
cp app-bin truncated
truncate -s -1 truncated
set +e
./truncated 2> truncated.err
status=$?
set -e
test "$status" -eq 74 || fail "a truncated binary exited $status, not 74"
grep -q 'missing or damaged' truncated.err || fail "truncated: $(cat truncated.err)"

# --append refuses the options only linking supports; nothing is written.
for option in --link --cc=gcc --lto --target=aarch64-linux-gnu; do
    set +e
    build app-moved/app.d6 -o refused --append "$option" 2> refused.err
    status=$?
    set -e
    test "$status" -eq 64 || fail "--append $option exited $status, not 64"
    grep -q "can't be combined" refused.err || fail "--append $option: $(cat refused.err)"
    test ! -e refused || fail "--append $option wrote a binary"
done

# A failed write leaves neither the output nor a temporary file behind.
set +e
build app-moved/app.d6 -o missing-dir/app --append 2> missing.err
status=$?
set -e
test "$status" -eq 74 || fail "an unwritable output exited $status, not 74"
grep -q "cannot create 'missing-dir/app'" missing.err || fail "unwritable: $(cat missing.err)"
compgen -G '*.d6-build-*' > /dev/null && fail "left a temporary file"

# --runtime appends to another d6 instead of this one (cross builds); it implies --append.
# The first byte where d6 and a binary appended to it differ is the marker's flag (cmp counts
# from 1; grep -b isn't portable to BusyBox). The fingerprint (44 bytes) follows the flag, then
# the version.
flag="$({ cmp "$d6" app-bin || true; } | awk '{ for (i = 1; i <= NF; i++) if ($i ~ /^[0-9]+,$/) { print $i + 0 - 1; exit } }')"
test -n "$flag" || fail "no marker flag found by comparing d6 with a built binary"
patch_byte() { printf "$3" | dd of="$1" bs=1 seek="$2" conv=notrunc 2> /dev/null; }
cp "$d6" runtime-d6
fingerprint_at=$((flag + 1))
version_at=$((flag + 45))
# The other d6 is a copy of this one whose version text says 7 where it said 2: the image
# fingerprint still matches, and the built program reports the runtime's version.
patch_byte runtime-d6 "$version_at" 7
runtime_version="7${d6_version#?}"
build app-moved/app.d6 -o cross-bin --runtime=runtime-d6 > runtime.log
grep -qx "d6: built 'cross-bin'" runtime.log || fail "--runtime: $(cat runtime.log)"
(cd elsewhere && ../cross-bin r | tail -n 1) | grep -qx '\["r"\]' || fail "--runtime binary did not run"
test "$(./cross-bin --version)" = "cross-bin (d6 $runtime_version)" \
    || fail "--runtime --version: $(./cross-bin --version)"

# A runtime that can't read this d6's images, or isn't a d6 at all, is refused; nothing is
# written. The build id is the fingerprint's tenth field.
cp "$d6" other-sources
patch_byte other-sources $((fingerprint_at + 36)) '\377'
cp "$d6" other-version
patch_byte other-version $((fingerprint_at + 36)) '\377'
patch_byte other-version "$version_at" 9
printf '#!/bin/sh\n' > not-elf
expect_refused() {
    local expected_status="$1" message="$2"
    shift 2
    set +e
    build app-moved/app.d6 -o refused "$@" 2> refused.err
    local status=$?
    set -e
    test "$status" -eq "$expected_status" || fail "$* exited $status, not $expected_status"
    grep -qF -- "$message" refused.err || fail "$*: $(cat refused.err)"
    test ! -e refused || fail "$* wrote a binary"
}
expect_refused 74 "was built from different sources than this d6" --runtime=other-sources
expect_refused 74 "is d6 9${d6_version#?}, but this is d6 $d6_version" --runtime=other-version
expect_refused 74 "is a program built by d6 build, not d6 itself" --runtime=cross-bin
expect_refused 74 "is not a Linux or FreeBSD executable" --runtime=not-elf
true_path="$(command -v true)"
case "$true_path" in
/*) expect_refused 74 "is not a d6 that programs can be appended to" --runtime="$true_path" ;;
esac
expect_refused 74 "cannot open runtime 'no-such-d6'" --runtime=no-such-d6
expect_refused 64 "--runtime needs the path of a d6 executable" --runtime=
for option in --link --cc=gcc --lto --target=aarch64-linux-gnu; do
    expect_refused 64 "--runtime and ${option%%=*} can't be combined" --runtime=runtime-d6 "$option"
done

printf '%s\n' "append build passed"
