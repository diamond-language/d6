# The commands of an app's dev.sh: start, stop, restart, status, logs, seed and run. dev.sh sets SERVICES, HEALTH_PATH
# and BACKEND_LOG, defines port_of, launch and seed, and then sources this file.
#
# This is a copy of the app_scripts cut's file; change it there, not here.
set -euo pipefail
cd "$(dirname "$0")"

ROOT=$PWD
RUN=$ROOT/.run
DIAMOND_BIN=${DIAMOND_BIN:-d6}
export LOG_FORMAT=${LOG_FORMAT:-text}   # the backend's log, easier to follow than its default, JSON
DEV_HOST=${DEV_HOST:-127.0.0.1}      # where the web apps listen; 0.0.0.0 makes them reachable from other machines

die() { echo "dev.sh: $*" >&2; exit 1; }

# The address to print for a web app: loopback as is, otherwise this machine's first address.
shown_host() {
    if [[ $DEV_HOST == 0.0.0.0 ]]; then hostname -I | awk '{print $1}'; else echo "$DEV_HOST"; fi
}

url_of() {
    case $1 in
        backend) echo "http://127.0.0.1:$(port_of backend)$HEALTH_PATH" ;;
        *) echo "http://$(shown_host):$(port_of "$1")/" ;;
    esac
}

# The URL to show for a service: the backend's without its health path.
shown_url() {
    local url
    url=$(url_of "$1")
    echo "${url%"$HEALTH_PATH"}"
}

pidfile() { echo "$RUN/$1.pid"; }
logfile() { echo "$RUN/$1.log"; }

# The pid of a running service, or nothing (a stale pid file is removed).
running_pid() {
    local f pid
    f=$(pidfile "$1")
    [[ -f $f ]] || return 0
    pid=$(<"$f")
    if kill -0 "$pid" 2>/dev/null; then echo "$pid"; else rm -f "$f"; fi
}

# True when the backend's code changed after it started (a branch switch, a pull, an edit): it keeps running the old
# code until restarted. The web apps reload themselves, so only the backend can go stale. The pid file's time is the start time.
backend_stale() {
    [[ -n $(running_pid backend) ]] || return 1
    [[ -n $(find backend/main.d6 backend/lib backend/Cutfile backend/Cutfile.lock -type f \
        \( -name '*.d6' -o -name '*.graphql' -o -name 'Cutfile*' \) -newer "$(pidfile backend)" -print -quit 2>/dev/null) ]]
}

# Installs the backend's cuts when they are missing or older than Cutfile.lock (after a pull or a branch switch), since
# a backend running against stale cuts fails in confusing ways (an undefined function the new lockfile's version has).
ensure_cuts() {
    if [[ -d backend/cuts && ! backend/Cutfile.lock -nt backend/cuts ]]; then return 0; fi
    command -v facet >/dev/null || die "backend: its cuts are missing or out of date, and facet is not on PATH"
    echo "backend: installing cuts (facet install)"
    (cd backend && facet install >/dev/null) || die "facet install failed in backend/"
    touch backend/cuts
}

# The web apps' dependencies, installed once (and again when package-lock.json changes).
ensure_node_modules() {
    if [[ -d frontend/node_modules && ! frontend/package-lock.json -nt frontend/node_modules ]]; then return 0; fi
    command -v npm >/dev/null || die "npm is required for the web apps"
    echo "frontend: installing dependencies (npm ci)"
    (cd frontend && npm ci --no-audit --no-fund >/dev/null) || die "npm ci failed in frontend/"
    touch frontend/node_modules
}

port_busy() { (exec 3<>"/dev/tcp/127.0.0.1/$1") 2>/dev/null; }

check_service() {
    local s
    for s in "${SERVICES[@]}"; do [[ $1 == "$s" ]] && return 0; done
    die "unknown service '$1' (${SERVICES[*]})"
}

# Services named on the command line, or all of them.
pick() {
    if [[ $# -eq 0 ]]; then printf '%s\n' "${SERVICES[@]}"; return; fi
    local s
    for s in "$@"; do check_service "$s"; echo "$s"; done
}

start_one() {
    local s=$1 pid
    pid=$(running_pid "$s")
    if [[ -n $pid ]]; then
        echo "$s: already running (pid $pid)"
        if [[ $s == backend ]] && backend_stale; then echo "backend: its code changed since it started; run ./dev.sh restart backend to pick that up" >&2; fi
        return 0
    fi
    port_busy "$(port_of "$s")" && die "$s: port $(port_of "$s") is already in use by something else"
    if [[ $s == backend ]]; then ensure_cuts; else ensure_node_modules; fi
    mkdir -p "$RUN"
    # setsid makes the service a process-group leader (pid == pgid), so stop reaches npx's child too.
    setsid "$ROOT/dev.sh" _launch "$s" >"$(logfile "$s")" 2>&1 < /dev/null &
    echo "$!" >"$(pidfile "$s")"
    disown
}

wait_ready() {
    local s=$1 url i
    url=$(url_of "$s")
    for ((i = 0; i < 300; i++)); do
        if [[ -z $(running_pid "$s") ]]; then
            echo "$s: exited during start; last log lines:" >&2
            tail -n 15 "$(logfile "$s")" >&2
            return 1
        fi
        if curl -fs -o /dev/null "$url"; then return 0; fi
        sleep 0.2
    done
    echo "$s: did not answer at $url within 60 seconds; see $(logfile "$s")" >&2
    return 1
}

cmd_start() {
    command -v "$DIAMOND_BIN" >/dev/null || die "$DIAMOND_BIN not found (set DIAMOND_BIN)"
    command -v curl >/dev/null || die "curl is required"
    local chosen services s failed=0
    chosen=$(pick "$@") || exit 1
    mapfile -t services <<<"$chosen"
    for s in "${services[@]}"; do start_one "$s"; done
    for s in "${services[@]}"; do
        if wait_ready "$s"; then echo "$s: up at $(shown_url "$s")  (pid $(running_pid "$s"))"; else failed=1; fi
    done
    if ((failed)); then cmd_stop "${services[@]}" >/dev/null; exit 1; fi
}

stop_one() {
    local s=$1 pid i
    pid=$(running_pid "$s")
    if [[ -z $pid ]]; then echo "$s: not running"; return 0; fi
    # Signal the whole group (npx -> node), falling back to the single pid.
    kill -TERM -- "-$pid" 2>/dev/null || kill -TERM "$pid" 2>/dev/null || true
    for ((i = 0; i < 100; i++)); do
        kill -0 "$pid" 2>/dev/null || break
        sleep 0.1
    done
    if kill -0 "$pid" 2>/dev/null; then
        kill -KILL -- "-$pid" 2>/dev/null || kill -KILL "$pid" 2>/dev/null || true
        echo "$s: killed (did not stop within 10 seconds)"
    else
        echo "$s: stopped"
    fi
    rm -f "$(pidfile "$s")"
}

cmd_stop() {
    local chosen s
    chosen=$(pick "$@") || exit 1
    # Reverse order: the web apps go before the backend they proxy to.
    for s in $(tac <<<"$chosen"); do stop_one "$s"; done
}

cmd_status() {
    local s pid state
    for s in "${SERVICES[@]}"; do
        pid=$(running_pid "$s")
        if [[ -z $pid ]]; then
            state="stopped"
            if port_busy "$(port_of "$s")"; then state="stopped (port $(port_of "$s") is used by another process)"; fi
        elif curl -fs -o /dev/null "$(url_of "$s")"; then
            state="running  pid $pid  $(shown_url "$s")"
            if [[ $s == backend ]] && backend_stale; then state+="  STALE: code changed since start (./dev.sh restart backend)"; fi
        else
            state="starting or unhealthy  pid $pid"
        fi
        printf '%-10s %s\n' "$s" "$state"
    done
}

cmd_logs() {
    local chosen files=() s
    chosen=$(pick "$@") || exit 1
    for s in $chosen; do
        [[ -f $(logfile "$s") ]] && files+=("$(logfile "$s")")
        [[ $s == backend && -f $BACKEND_LOG ]] && files+=("$BACKEND_LOG")
    done
    [[ ${#files[@]} -gt 0 ]] || die "no logs yet (start something first)"
    exec tail -n 40 -F "${files[@]}"
}

cmd_run() {
    cmd_start
    trap 'echo; cmd_stop; exit 0' INT TERM
    echo "running; Ctrl-C stops everything"
    local s
    while true; do
        for s in "${SERVICES[@]}"; do
            if [[ -z $(running_pid "$s") ]]; then
                echo "$s exited; stopping the rest (log: $(logfile "$s"))" >&2
                cmd_stop >/dev/null
                exit 1
            fi
        done
        sleep 1
    done
}

# The comment block at the top of dev.sh.
usage() { awk 'NR > 1 && /^#/ { sub(/^# ?/, ""); print; next } NR > 1 { exit }' "$0"; }

case ${1:-} in
    start) shift; cmd_start "$@" ;;
    stop) shift; cmd_stop "$@" ;;
    restart) shift; cmd_stop "$@" >/dev/null; cmd_start "$@" ;;
    status) cmd_status ;;
    logs) shift; cmd_logs "$@" ;;
    seed) shift; ensure_cuts; seed "$@" ;;
    run) cmd_run ;;
    _launch) launch "$2" ;;
    *) usage; exit 2 ;;
esac
