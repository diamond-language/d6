#!/usr/bin/env bash
set -euo pipefail

# Bytecode caching (docs/caching.md) only ever exists inside diamond_run_
# source's own auto-dispatch (src/run_source.c) -- the real `diamond`
# CLI's own entry point, not build/run_cases's diamond_run_source_with_
# template. It can't be exercised from tests/cases/*.d6 at all for
# exactly that reason (see docs/caching.md's own "what's explicitly not
# covered"), so every check here goes through a real `diamond` subprocess
# in its own temp directory instead, the same shape tests/dap_test.sh/
# tests/exit_test.sh already use for whatever they can't express as an
# ordinary corpus case either.

diamond="$(realpath ./build/diamond)"
# The fixtures below assert through their final top-level value, which a
# script run prints only with DIAMOND_PRINT_RESULT set.
export DIAMOND_PRINT_RESULT=1
repo_root="$(pwd)"
count=0

work="$(realpath "$(mktemp -d)")"
trap 'chmod -R u+w "$work" 2>/dev/null; rm -rf "$work"' EXIT

# Caches live in one directory, not beside scripts (docs/caching.md); keep this
# run's apart from the user's own.
export DIAMOND_CACHE_DIR="$work/cache-dir"
unset XDG_CACHE_HOME
cache_of() { "$diamond" cache path "$1"; }
size_of() { stat -c %s "$1" 2>/dev/null || stat -f %z "$1"; }

cat > "$work/lib.d6" <<'EOF'
def helper(n)
  n * 2
end
EOF
cat > "$work/app.d6" <<'EOF'
require "./lib"
helper(21)
EOF

# --- first run: no cache yet -- a miss, followed by a write, and the
# ordinary correct result either way ---
[[ ! -f "$(cache_of "$work/app.d6")" ]]
out="$(cd "$work" && DIAMOND_TRACE_CACHE=1 "$diamond" app.d6 2>&1)"
[[ "$out" == *"cache: miss $(cache_of "$work/app.d6")"* ]]
[[ "$out" == *"cache: wrote $(cache_of "$work/app.d6")"* ]]
[[ "$out" == *$'\n'"42" ]]
[[ -f "$(cache_of "$work/app.d6")" ]]
count=$((count + 1))

# --- second run, source unchanged: a hit, no re-write, same result ---
out="$(cd "$work" && DIAMOND_TRACE_CACHE=1 "$diamond" app.d6 2>&1)"
[[ "$out" == *"cache: hit $(cache_of "$work/app.d6")"* ]]
[[ "$out" != *"cache: wrote"* ]]
[[ "$out" == *$'\n'"42" ]]
count=$((count + 1))

# --- editing only the required file (entry file untouched) still
# invalidates -- the cache key covers the whole expanded bundle, not
# just the one path named on the command line ---
sed -i.bak 's/n \* 2/n * 3/' "$work/lib.d6"
out="$(cd "$work" && DIAMOND_TRACE_CACHE=1 "$diamond" app.d6 2>&1)"
[[ "$out" == *"cache: miss"* ]]
[[ "$out" == *$'\n'"63" ]]
count=$((count + 1))

# --- a truncated/corrupted .d6c falls back to a clean recompile, never
# a crash, and never a wrong result ---
head -c 40 /dev/urandom > "$(cache_of "$work/app.d6")"
out="$(cd "$work" && DIAMOND_TRACE_CACHE=1 "$diamond" app.d6 2>&1)"
[[ "$out" == *"cache: miss"* ]]
[[ "$out" == *$'\n'"63" ]]
count=$((count + 1))

: > "$(cache_of "$work/app.d6")"
out="$(cd "$work" && DIAMOND_TRACE_CACHE=1 "$diamond" app.d6 2>&1)"
[[ "$out" == *"cache: miss"* ]]
[[ "$out" == *$'\n'"63" ]]
count=$((count + 1))

# --- a .d6c whose body was damaged after it was written (bit rot, a partial
# overwrite) is a miss, not a crash: the header still matches, so only the
# body checksum can notice ---
(cd "$work" && "$diamond" app.d6 >/dev/null)
size="$(size_of "$(cache_of "$work/app.d6")")"
printf '\xff' | dd of="$(cache_of "$work/app.d6")" bs=1 seek=$((size / 2)) conv=notrunc 2>/dev/null
out="$(cd "$work" && DIAMOND_TRACE_CACHE=1 "$diamond" app.d6 2>&1)"
[[ "$out" == *"cache: miss"* ]]
[[ "$out" == *$'\n'"63" ]]
count=$((count + 1))

# --- the checksum only catches accidents. Re-sign deliberately mutated
# bodies so the structural and bytecode validation has to hold on its own:
# every mutant must be rejected (a miss, clean recompile), run to a normal
# exit, or run on -- never die on a signal ---
cat > "$work/forge.d6" <<'EOF2'
class Animal
  def initialize(name: String)
    @name = name
  end
  def speak() = "#{@name} makes a sound"
end
class Dog < Animal
  def speak() = "#{@name} barks"
end
h = {"a": 1, "b": [1, 2, 3]}
total = 0
(0..9).each() do |i| total += i * 2 end
puts(Dog.new("rex").speak())
puts(h["b"].map() do |x| x + total end.to_s())
EOF2
(cd "$work" && "$diamond" forge.d6 >/dev/null)
forged_crashes="$(cd "$work" && "$diamond" "$repo_root/tests/forge_cache.d6" "$diamond" forge.d6 200)"
[[ "$forged_crashes" == "0" ]]
count=$((count + 1))

# --- DIAMOND_NO_CACHE=1 skips it entirely -- no trace output, no
# rewritten .d6c even though one already exists from the runs above ---
rm -f "$(cache_of "$work/app.d6")"
out="$(cd "$work" && DIAMOND_NO_CACHE=1 DIAMOND_TRACE_CACHE=1 "$diamond" app.d6 2>&1)"
[[ "$out" != *"cache:"* ]]
[[ ! -f "$(cache_of "$work/app.d6")" ]]
count=$((count + 1))

# --- -e never creates a cache file, anywhere, regardless of cwd ---
rm -rf "$DIAMOND_CACHE_DIR"
(cd "$work" && DIAMOND_TRACE_CACHE=1 "$diamond" -e '1 + 1' >/dev/null 2>&1)
[[ ! -e "$DIAMOND_CACHE_DIR" && -z "$(find "$work" -name '*.d6c' 2>/dev/null)" ]]
count=$((count + 1))

# --- string constants are stored compactly: 400 distinct string
# literals used to cost 4KB each (1.6MB on top of the prelude); the whole
# cache must stay a small fraction of that, and still load correctly ---
{
    printf 'words = []\n'
    for i in $(seq 1 400); do printf 'words.push("literal number %s")\n' "$i"; done
    printf 'words.length()\n'
} > "$work/strings.d6"
(cd "$work" && "$diamond" strings.d6 >/dev/null)
printf '1\n' > "$work/tiny.d6"
(cd "$work" && "$diamond" tiny.d6 >/dev/null)
prelude_only="$(size_of "$(cache_of "$work/tiny.d6")")"
with_strings="$(size_of "$(cache_of "$work/strings.d6")")"
(( with_strings - prelude_only < 400 * 1024 ))
[[ "$(cd "$work" && "$diamond" strings.d6)" == "400" ]]
count=$((count + 1))

# A full module table must survive serialization, including calls and
# includes referring to its final entry.
cp tests/cases/module_limit_boundary.d6 "$work/modules.d6"
out="$(cd "$work" && DIAMOND_TRACE_CACHE=1 "$diamond" modules.d6 2>&1)"
[[ "$out" == *"cache: wrote"* ]]
[[ "$out" == *$'\n'"[42, 42, 42, 42]" ]]
out="$(cd "$work" && DIAMOND_TRACE_CACHE=1 "$diamond" modules.d6 2>&1)"
[[ "$out" == *"cache: hit"* ]]
[[ "$out" == *$'\n'"[42, 42, 42, 42]" ]]
count=$((count + 1))

# --- a cache does not carry the prelude: the binary already embeds it, so a
# trivial script's file stays small (it was about 4 MB with the prelude), and
# the program still runs from the cache with identical output ---
printf 'puts(6 * 7)\n' > "$work/small.d6"
(cd "$work" && "$diamond" small.d6 >/dev/null)
small_size="$(size_of "$(cache_of "$work/small.d6")")"
(( small_size < 200 * 1024 ))
out="$(cd "$work" && DIAMOND_TRACE_CACHE=1 "$diamond" small.d6 2>&1)"
[[ "$out" == *"cache: hit"* ]]
[[ "$out" == *$'\n'"42"$'\n'"nil" ]]
count=$((count + 1))

# --- a program that uses JSON is compiled against the same embedded prelude
# (which includes JSON), so its cache stays small too and still round-trips ---
printf 'puts(JSON.stringify({"a": [1, 2]}))\n' > "$work/json.d6"
first="$(cd "$work" && "$diamond" json.d6)"
json_size="$(size_of "$(cache_of "$work/json.d6")")"
(( json_size < 200 * 1024 ))
out="$(cd "$work" && DIAMOND_TRACE_CACHE=1 "$diamond" json.d6 2>&1)"
[[ "$out" == *"cache: hit"* ]]
[[ "$out" == *"$first" ]]
count=$((count + 1))

# --- `diamond cache clear`: removes caches, only real ones, never follows links ---
mkdir -p "$work/clear/sub"
printf 'puts(1)\n' > "$work/clear/a.d6"
printf 'puts(2)\n' > "$work/clear/sub/b.d6"
(cd "$work/clear" && "$diamond" a.d6 >/dev/null && "$diamond" sub/b.d6 >/dev/null)
# A leftover sibling cache from d6 before 2.1 (never read now), and an unrelated
# file that only shares the suffix.
cp "$(cache_of "$work/clear/a.d6")" "$work/clear/a.d6c"
printf 'not a cache' > "$work/clear/unrelated.d6c"
[[ -f "$(cache_of "$work/clear/a.d6")" && -f "$(cache_of "$work/clear/sub/b.d6")" ]]

out="$("$diamond" cache clear --dry-run "$work/clear")"
[[ "$out" == *"would remove 3 cache files"* ]]
[[ -f "$(cache_of "$work/clear/a.d6")" && -f "$(cache_of "$work/clear/sub/b.d6")" && -f "$work/clear/a.d6c" ]]
count=$((count + 1))

out="$("$diamond" cache clear "$work/clear/a.d6")"
[[ "$out" == *"removed 2 cache files"* ]]
[[ ! -f "$(cache_of "$work/clear/a.d6")" && ! -f "$work/clear/a.d6c" && -f "$(cache_of "$work/clear/sub/b.d6")" ]]
count=$((count + 1))

# With no path, everything in the cache directory goes, wherever its script is.
out="$(cd / && "$diamond" cache clear)"
[[ "$out" == *"removed "*" cache file"* ]]
[[ ! -f "$(cache_of "$work/clear/sub/b.d6")" ]]
[[ "$(cat "$work/clear/unrelated.d6c")" == "not a cache" ]]
count=$((count + 1))

# A script whose cache was cleared simply recompiles and rewrites it.
out="$(cd "$work/clear" && DIAMOND_TRACE_CACHE=1 "$diamond" a.d6 2>&1)"
[[ "$out" == *"cache: miss"* && "$out" == *"cache: wrote"* ]]
count=$((count + 1))

# --- a cache is read only from the cache directory, and only when nobody but
# its owner can write it: a planted file must never run in place of the script ---
mkdir -p "$work/trust"
printf 'puts("the script")\n' > "$work/trust/app.d6"
printf 'puts("planted")\n' > "$work/trust/other.d6"
(cd "$work/trust" && "$diamond" app.d6 >/dev/null && "$diamond" other.d6 >/dev/null)
# A cache beside the script, as d6 before 2.1 wrote them, is ignored.
cp "$(cache_of "$work/trust/other.d6")" "$work/trust/app.d6c"
[[ "$(cd "$work/trust" && "$diamond" app.d6)" == "the script"$'\n'nil ]]
# The cache file must not be group- or world-writable, nor a symbolic link.
app_cache="$(cache_of "$work/trust/app.d6")"
chmod g+w "$app_cache"
out="$(cd "$work/trust" && DIAMOND_TRACE_CACHE=1 "$diamond" app.d6 2>&1)"
[[ "$out" == *"cache: miss"* && "$out" == *"the script"* && "$out" != *planted* ]]
[[ "$(stat -c %a "$app_cache" 2>/dev/null || stat -f %Lp "$app_cache")" == 644 ]]
mv "$app_cache" "$work/trust/elsewhere.d6c"
ln -s "$work/trust/elsewhere.d6c" "$app_cache"
out="$(cd "$work/trust" && DIAMOND_TRACE_CACHE=1 "$diamond" app.d6 2>&1)"
[[ "$out" == *"cache: miss"* ]]
# Nor may the directory be: then there is no caching at all.
chmod o+w "$DIAMOND_CACHE_DIR"
out="$(cd "$work/trust" && DIAMOND_TRACE_CACHE=1 "$diamond" app.d6 2>&1)"
chmod o-w "$DIAMOND_CACHE_DIR"
[[ "$out" == "the script"$'\n'nil ]]
# A new default directory is private.
fresh_home="$work/home"
mkdir "$fresh_home"
(cd "$work/trust" && env -u DIAMOND_CACHE_DIR HOME="$fresh_home" "$diamond" app.d6 >/dev/null)
[[ "$(stat -c %a "$fresh_home/.cache/d6" 2>/dev/null || stat -f %Lp "$fresh_home/.cache/d6")" == 700 ]]
[[ -n "$(find "$fresh_home/.cache/d6" -name '*.d6c')" ]]
count=$((count + 1))

# --- `diamond cache warm`: compile and cache without running ---
mkdir -p "$work/warm"
printf 'puts("ran")\n' > "$work/warm/app.d6"
out="$("$diamond" cache warm "$work/warm/app.d6")"
[[ "$out" == "cached $(cache_of "$work/warm/app.d6")" ]]
[[ -f "$(cache_of "$work/warm/app.d6")" ]]
# It did not run the program, and a later run reads the warmed cache.
[[ "$out" != *"ran"* ]]
out="$(cd "$work/warm" && DIAMOND_TRACE_CACHE=1 "$diamond" app.d6 2>&1)"
[[ "$out" == *"cache: hit"* && "$out" == *"ran"* ]]
out="$("$diamond" cache warm "$work/warm/app.d6")"
[[ "$out" == "up to date "* ]]
count=$((count + 1))

# A program that does not compile is reported and leaves no cache behind.
printf 'puts(\n' > "$work/warm/bad.d6"
status=0
"$diamond" cache warm "$work/warm/bad.d6" >/dev/null 2>&1 || status=$?
[[ "$status" == 65 && ! -f "$(cache_of "$work/warm/bad.d6")" ]]
count=$((count + 1))

# A read-only cache directory holding a warmed cache still reads it, as an image
# whose cache was warmed at build time does (skipped as root, which can write anywhere).
if [[ "$(id -u)" != 0 ]]; then
    mkdir -p "$work/ro"
    printf 'puts("from ro")\n' > "$work/ro/app.d6"
    "$diamond" cache warm "$work/ro/app.d6" >/dev/null
    chmod a-w "$DIAMOND_CACHE_DIR"
    out="$(cd "$work/ro" && DIAMOND_TRACE_CACHE=1 "$diamond" app.d6 2>&1)"
    [[ "$out" == *"cache: hit"* && "$out" == *"from ro"* ]]
    # Warming where nothing can be written says so instead of claiming success.
    printf 'puts(1)\n' > "$work/ro/other.d6"
    status=0
    "$diamond" cache warm "$work/ro/other.d6" >/dev/null 2>&1 || status=$?
    chmod u+w "$DIAMOND_CACHE_DIR"
    [[ "$status" == 73 ]]
    count=$((count + 1))
fi


# Type sets survive the compact cache encoding (unions, typed Callable
# parameters, nested element types), and a program full of typed calls keeps a
# cache near the size of its code: whole 354-byte type sets once made it 4x.
mkdir -p "$work/sets"
cat > "$work/sets/app.d6" <<'D6'
def twice(callback: Callable[[Int], Int]) -> Int = callback(callback(1))
def pick(value: Int | String | Nil | Bool | Float | Array[Int] | Hash[String, Int] | Time) -> String = value.to_s()
def total(values: Array[Int]) -> Int = values.sum()
def g(a: Int) = a
def add_one(value: Int) -> Int = value + 1
puts(twice(add_one))
puts(pick("s") + pick(2) + pick(nil))
puts(total([1, 2, 3]))
D6
for i in $(seq 1 1000); do printf 'y = g(%s)\n' "$i"; done >> "$work/sets/app.d6"
first="$("$diamond" "$work/sets/app.d6")"
second="$(DIAMOND_TRACE_CACHE=1 "$diamond" "$work/sets/app.d6" 2>&1)"
[[ "$first" == $'3\ns2nil\n6'* && "$second" == *"cache: hit"* && "$second" == *$'3\ns2nil\n6'* ]]
(( $(wc -c < "$(cache_of "$work/sets/app.d6")") < 400000 ))
count=$((count + 1))

echo "$count cache tests passed"
