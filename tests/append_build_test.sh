#!/usr/bin/env bash
# `d6 build --append`: the binary is a copy of d6 with the compiled program at the end of
# the file, made without a C compiler (docs/deployment.md, "How a binary is made"). The
# debug build links by default, so every build here asks for --append.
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
    printf '%s\n' "append build: not supported on $(uname -s), refusal checked"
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
./app-bin | head -n 1 | grep -qx 'hello world' || fail "rebuild over an existing binary"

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

printf '%s\n' "append build passed"
