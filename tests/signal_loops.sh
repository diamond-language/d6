#!/usr/bin/env bash
# A trapped signal runs its handler inside every kind of loop, compiled or not. Compiled loops used to
# look only at a supervisor's stop flag, so a busy program with DIAMOND_JIT=1 ignored SIGTERM.
# d6 runs directly, not under timeout(1), which forwards only the first TERM.
set -euo pipefail
diamond="${DIAMOND_BIN:-./build/d6}"
export DIAMOND_NO_CACHE=1 DIAMOND_PRINT_RESULT=0
work="$(mktemp -d)"
trap 'kill -KILL $(jobs -p) 2>/dev/null || true; rm -rf "$work"' EXIT

cat >"$work/loops.d6" <<'D6'
class Stop < StandardError
end

class Flag
  attr_reader hit
  def initialize() = @hit = false
  def set() = @hit = true
  def wait() -> Int
    n = 0
    while !@hit
      n += 1
    end
    n
  end
end

FLAG = Flag.new()
def set_flag() = FLAG.set()
def stop() = raise(Stop.new("stopped"))
def quit() = exit(7)

def count(limit: Int) -> Int
  n = 0
  while n < limit
    n += 1
  end
  n
end

def rescued(limit: Int) -> String
  n = 0
  begin
    while n < limit
      n += 1
    end
    "finished"
  rescue error: Stop
    "rescued"
  end
end

def tail(n: Int) -> Int
  if n == 0 then return 0 end
  tail(n - 1)
end

def wait_on(channel)
  loop do
    begin
      return channel.try_receive()
    rescue error: WouldBlockError
      channel.wait_readable([], nil)
    end
    if FLAG.hit then return "woken" end
  end
end

LONG = 1_000_000_000_000
case ARGV[0]
when "flag"
  Signal.trap("TERM", set_flag)
  puts("ready")
  FLAG.wait()
  puts("done")
when "raise"
  Signal.trap("TERM", stop)
  puts("ready")
  begin
    count(LONG)
  rescue error: Stop
    puts("done")
  end
when "rescue"
  Signal.trap("TERM", stop)
  puts("ready")
  puts(if rescued(LONG) == "rescued" then "done" else "wrong" end)
when "exit"
  Signal.trap("TERM", quit)
  puts("ready")
  count(LONG)
when "tail"
  Signal.trap("TERM", stop)
  puts("ready")
  begin
    tail(LONG)
  rescue error: Stop
    puts("done")
  end
when "times"
  Signal.trap("TERM", stop)
  total = 0
  puts("ready")
  begin
    LONG.times() do |n| total += 1 end
  rescue error: Stop
    puts("done")
  end
when "each"
  Signal.trap("TERM", stop)
  numbers = [1, 2, 3]
  puts("ready")
  begin
    numbers.each() do |n| numbers.push(n) if numbers.length() < 4; count(LONG) end
  rescue error: Stop
    puts("done")
  end
when "wait"
  Signal.trap("TERM", set_flag)
  puts("ready")
  if wait_on(Channel.new(1)) == "woken" then puts("done") end
end
D6

check() {
    local kind="$1" jit="$2" out="$work/$1-$2" pid status=0
    DIAMOND_JIT="$jit" DIAMOND_JIT_THRESHOLD=1 "$diamond" "$work/loops.d6" "$kind" >"$out" 2>&1 &
    pid=$!
    for ((attempt = 0; attempt < 400; attempt++)); do
        if grep -qsx ready "$out"; then break; fi
        sleep 0.05
    done
    sleep 0.2   # into the loop
    kill -TERM "$pid" 2>/dev/null || true
    for ((attempt = 0; attempt < 400; attempt++)); do
        if ! kill -0 "$pid" 2>/dev/null; then break; fi
        sleep 0.05
    done
    if kill -KILL "$pid" 2>/dev/null; then
        echo "signal loops: '$kind' with DIAMOND_JIT=$jit ignored SIGTERM" >&2
        return 1
    fi
    wait "$pid" || status=$?
    if [[ "$kind" == exit && "$status" == 7 ]]; then return 0; fi
    if [[ "$status" == 0 && "$(tail -n 1 "$out")" == done ]]; then return 0; fi
    echo "signal loops: '$kind' with DIAMOND_JIT=$jit ended with status $status:" >&2
    cat "$out" >&2
    return 1
}

checks=()
for jit in 0 1; do
    for kind in flag raise rescue exit tail times each wait; do
        check "$kind" "$jit" &
        checks+=("$!")
    done
done
failed=0
for pid in "${checks[@]}"; do wait "$pid" || failed=1; done
exit "$failed"
