#!/usr/bin/env bash
# Compares the bytecode the native compiler and the self-hosted one (selfhost/parser.d6)
# emit for the same program, function by function. tools/self_host_survey.sh checks that
# the two compiled programs print the same thing; this finds the places where they don't
# compile the same thing anyway.
#
#   tools/self_host_bytecode_diff.sh FILE [FUNCTION]
#   tools/self_host_bytecode_diff.sh --prelude [FUNCTION]
#   tools/self_host_bytecode_diff.sh --survey [OUTPUT_FILE]
#
# FILE: a summary of the program's own functions (the top level and each `def`, in
# declaration order), then the call differences of each function whose calls differ.
# With FUNCTION (a name the dump prints after "=="), the whole normalized diff of every
# function of that name instead. --prelude does the same for the core prelude.
#
# --survey runs every tests/cases program with an .expected file, as
# tools/self_host_survey.sh does (SURVEY_JOBS, SURVEY_TIMEOUT), and writes one
# tab-separated line per case: the case, then the identical, calls-differ, code-differs and
# one-compiler-only counts and the names of the functions whose calls differ or that only
# one compiler makes, or "error" and the reason.
#
# Before comparing, code that only a patched-around jump skips is dropped (see
# drop_unreachable), and each instruction loses its offset, source position, register
# numbers and jump targets, and string and constant operands keep only their text: the two
# compilers allocate registers and number their tables and functions differently, so the
# dump names each function, method and field beside its index and only names are compared.
# Functions pair by name and occurrence. Each pair then lands in one of these groups:
#   identical     the normalized code matches.
#   calls differ  the methods, functions and super calls it makes, with argument counts,
#                 differ (INVOKE, INVOKE_MONO and INVOKE_BLOCK count as one kind, and CALL
#                 and TAIL_CALL as another). The compilers should never disagree here.
#   code differs  only the code around the calls differs. Most of this is optimization
#                 the native compiler does and the self-hosted one doesn't, such as fused
#                 integer instructions (ADD_INT_K) and fewer MOVEs and JUMPs.
#   one compiler only  a function only one compiler makes, such as a wrapper the native
#                 compiler generates for a method reference.
set -uo pipefail
cd "$(dirname "$0")/.."

diamond=build/d6

# Drops the instructions no branch reaches that follow an unconditional JUMP or
# UNWIND_JUMP. A single-pass compiler emits each path a later declaration might choose
# and patches a jump around the others (an implicit self call becomes a CALL or an
# INVOKE); the native compiler knows its declarations up front and emits one. Only code
# after those jumps is dropped, so code entered some other way (a block's landing offset
# after a RETURN) stays.
drop_unreachable() {
    LC_ALL=C awk '
        function flush(    i, j, changed, line) {
            if (count == 0) return
            # A line is live when the line before it falls through, or a branch names its offset.
            live[1] = 1
            changed = 1
            while (changed) {
                changed = 0
                for (i = 1; i <= count; i++) {
                    if (!live[i]) continue
                    if (i < count && !ends[i] && !live[i + 1]) { live[i + 1] = 1; changed = 1 }
                    if (target[i] != "" && (target[i] in at) && !live[at[target[i]]]) {
                        live[at[target[i]]] = 1; changed = 1
                    }
                }
            }
            for (i = 1; i <= count; i++) if (live[i] || offset[i] == "") print text[i]
            delete live; delete at; delete ends; delete target; delete offset; delete text
            count = 0
        }
        /^== / { flush(); print; next }
        {
            count++
            text[count] = $0
            offset[count] = ""
            target[count] = ""
            if (match($0, /^[0-9]{4} /)) {
                offset[count] = substr($0, 1, 4) + 0
                at[offset[count]] = count
                # The mnemonic is the third field: offset, line:column, mnemonic.
                ends[count] = ($3 == "JUMP" || $3 == "UNWIND_JUMP")
                if (match($0, /-> [0-9]+/)) target[count] = substr($0, RSTART + 3, RLENGTH - 3) + 0
            }
        }
        END { flush() }
    '
}

# The normalized dump: one "== name ==" line per function, then its instructions.
normalize() {
    drop_unreachable |
        sed -E 's/^[0-9]{4} +[0-9]+:[0-9]+ +//; s/\br[0-9]+\b/r/g; s/-> [0-9]+/-> L/g;
                s/\bs[0-9]+ \(/s(/g; s/\bk[0-9]+ \(/k(/g; s/\bf[0-9]+ \(/f(/g'
}

# One function's calls, one per line and sorted.
calls() {
    awk '$1 ~ /^(INVOKE|CALL|TAIL_CALL|SUPER)/ {
        op = $1
        sub(/^INVOKE_(MONO|BLOCK)$/, "INVOKE", op)
        sub(/^TAIL_CALL$/, "CALL", op)
        $1 = op
        print
    }' "$1" | sort
}

# Splits a normalized dump into DIR/0001, DIR/0002, ... (one per function, in dump order).
split_functions() {
    mkdir -p "$2"
    awk -v dir="$2" '/^== / { n++; file = sprintf("%s/%04d", dir, n) } { print > file }' "$1"
}

# Each section's number and the source position (line:col) of its first instruction.
first_positions() {
    awk '/^== / { n++; want = 1; next } want && /^[0-9]{4} +[0-9]+:[0-9]+ / { print n "\t" $2; want = 0 }'
}

# Writes WORK/native and WORK/self, the normalized complete dumps of FILE; on failure
# prints the reason and returns 1.
dump_both() {
    local file=$1 work=$2
    mkdir -p "$work"
    if ! DIAMOND_DUMP_ONLY=1 timeout "${SURVEY_TIMEOUT:-30}" \
        "$diamond" --dump-bytecode=all "$file" < /dev/null > "$work/native.raw" 2> "$work/err"; then
        echo "native: $(head -1 "$work/err")"
        return 1
    fi
    if ! printf '%s\n' "$file" | timeout "${SURVEY_TIMEOUT:-30}" \
        "$diamond" selfhost/parser_dump_bytecode.d6 > "$work/self.raw" 2> "$work/err"; then
        echo "self-hosted: $(head -1 "$work/err")"
        return 1
    fi
    normalize < "$work/native.raw" > "$work/native"
    normalize < "$work/self.raw" > "$work/self"
    rm -rf "$work/n" "$work/s"
    split_functions "$work/native" "$work/n"
    split_functions "$work/self" "$work/s"
    first_positions < "$work/native.raw" > "$work/n.positions"
    first_positions < "$work/self.raw" > "$work/s.positions"
}

# The number of sections (the top level and each function) the prelude alone makes, which
# a program's own functions follow. The top level (section 1) mixes the prelude's code
# with the program's and is always compared.
prelude_sections() {
    local work=$1
    : > "$work/empty.d6"
    dump_both "$work/empty.d6" "$work/prelude" >&2 || return 1
    find "$work/prelude/n" -type f | wc -l
}

section_name() { head -1 "$1" | sed -E 's/^== (.*) ==$/\1/'; }

# The sections to compare, as tab-separated lines: the native section's file, the
# self-hosted one's, and the name. Section 1 (the top level) pairs with section 1, and each
# compiler's sections from FIRST on (the program's own functions) pair by name and
# occurrence: the second `x` with the second `x`. Wrappers made at one source position
# pair by it first, since the compilers can make them in a different order. A function
# only one compiler made has "-" for the other file.
pair_sections() {
    pair_by_name "$@" | pair_by_similarity "$1"
}

# pair_sections' first pass: by name, position and occurrence.
pair_by_name() {
    local work=$1 first=$2 side file index
    for side in n s; do
        index=0
        for file in $(find "$work/$side" -type f -printf '%f\n' | sort); do
            index=$((index + 1))
            [[ "$index" == 1 || "$index" -ge "$first" ]] || continue
            printf '%s\t%s\t%s\t%s\n' "$side" "$file" "$(section_name "$work/$side/$file")" \
                "$(awk -v n="$((10#$file))" '$1 == n { print $2 }' "$work/$side.positions")"
        done
    done | awk -F'\t' '
        $1 == "n" { nfile[++nc] = $2; nname[nc] = $3; npos[nc] = $4; nseen[$3 SUBSEP $4]++ }
        $1 == "s" { sfile[++sc] = $2; sname[sc] = $3; spos[sc] = $4; sseen[$3 SUBSEP $4]++ }
        END {
            # A wrapper ("<bound method>", "<method reference>", ...) pairs with the one made
            # at the same source position first, when that position is one of a kind on both
            # sides: the compilers can make the wrappers of one program in a different order...
            for (i = 1; i <= nc; i++) {
                key = nname[i] SUBSEP npos[i]
                if (npos[i] == "" || nseen[key] != 1 || sseen[key] != 1 || nname[i] !~ /^</) continue
                for (j = 1; j <= sc; j++)
                    if (!sused[j] && sname[j] == nname[i] && spos[j] == npos[i]) {
                        mate[i] = j; sused[j] = 1; break
                    }
            }
            # ...then the rest of each name by occurrence.
            for (i = 1; i <= nc; i++) {
                if (i in mate) continue
                for (j = 1; j <= sc; j++)
                    if (!sused[j] && sname[j] == nname[i]) { mate[i] = j; sused[j] = 1; break }
            }
            for (i = 1; i <= nc; i++)
                printf "%s\t%s\t%s\n", nfile[i], (i in mate) ? sfile[mate[i]] : "-", nname[i]
            for (j = 1; j <= sc; j++)
                if (!sused[j]) printf "-\t%s\t%s\n", sfile[j], sname[j]
        }'
}

# pair_sections' second pass. A name one compiler makes more often than the other (a
# struct's generated == that its own == replaces, which only the native compiler still
# compiles) pairs each of the other side's sections with the section it differs from least,
# instead of by occurrence. Reads and writes pair_sections' lines.
pair_by_similarity() {
    local work=$1 native self name
    local -a lines=()
    local -A uneven=()
    while IFS=$'\t' read -r native self name; do
        lines+=("$native"$'\t'"$self"$'\t'"$name")
        [[ "$native" == - || "$self" == - ]] && uneven[$name]=1
    done
    local line
    for line in "${lines[@]}"; do
        IFS=$'\t' read -r native self name <<< "$line"
        [[ -n "${uneven[$name]:-}" ]] || printf '%s\n' "$line"
    done
    for name in "${!uneven[@]}"; do
        local -a natives=() selves=()
        for line in "${lines[@]}"; do
            IFS=$'\t' read -r native self _ <<< "$line"
            [[ "${line##*$'\t'}" == "$name" ]] || continue
            [[ "$native" == - ]] || natives+=("$native")
            [[ "$self" == - ]] || selves+=("$self")
        done
        local -A taken=()
        for self in "${selves[@]}"; do
            local best=- best_size=-1 size
            for native in "${natives[@]}"; do
                [[ -z "${taken[$native]:-}" ]] || continue
                size=$(diff "$work/n/$native" "$work/s/$self" | wc -l)
                if [[ "$best_size" -lt 0 || "$size" -lt "$best_size" ]]; then best=$native best_size=$size; fi
            done
            [[ "$best" == - ]] || taken[$best]=1
            printf '%s\t%s\t%s\n' "$best" "$self" "$name"
        done
        for native in "${natives[@]}"; do
            [[ -n "${taken[$native]:-}" ]] || printf '%s\t-\t%s\n' "$native" "$name"
        done
        unset taken natives selves
    done
}

# Prints "identical", "calls", "code", "native only" or "self-hosted only" for one pair.
classify() {
    local work=$1 native=$2 self=$3
    if [[ "$self" == - ]]; then
        echo "native only"
    elif [[ "$native" == - ]]; then
        echo "self-hosted only"
    elif cmp -s "$work/n/$native" "$work/s/$self"; then
        echo identical
    elif [[ "$(calls "$work/n/$native")" != "$(calls "$work/s/$self")" ]]; then
        echo calls
    else
        echo code
    fi
}

# One program: a summary and its call differences and one-sided functions, or every function
# named FUNCTION in full.
report() {
    local work=$1 first=$2 function=${3:-}
    local identical=0 calls_differ=0 code_differs=0 one_sided=0 found=0
    local native self name
    while IFS=$'\t' read -r native self name; do
        if [[ -n "$function" ]]; then
            [[ "$name" == "$function" ]] || continue
            found=1
            echo "== $name: native (<) vs self-hosted (>) =="
            diff "${native/#/$work/n/}" "${self/#/$work/s/}" 2> /dev/null | command grep '^[<>]' ||
                echo "(identical, or only one compiler made it)"
            continue
        fi
        case "$(classify "$work" "$native" "$self")" in
            identical) identical=$((identical + 1)) ;;
            code) code_differs=$((code_differs + 1)) ;;
            calls)
                calls_differ=$((calls_differ + 1))
                echo "== $name: calls differ, native (<) vs self-hosted (>) =="
                diff <(calls "$work/n/$native") <(calls "$work/s/$self") | command grep '^[<>]'
                ;;
            *)
                one_sided=$((one_sided + 1))
                echo "== $name: only the $(classify "$work" "$native" "$self" | sed 's/ only//') compiler makes it =="
                ;;
        esac
    done < <(pair_sections "$work" "$first")
    if [[ -n "$function" ]]; then
        [[ "$found" == 1 ]] || { echo "no function named $function" >&2; return 1; }
        return 0
    fi
    echo "identical: $identical, calls differ: $calls_differ, code differs: $code_differs," \
        "one compiler only: $one_sided"
}

if [[ "${1:-}" == --case ]]; then
    name=$2 work=$3 first=$4
    env_file="tests/cases/$name.env"
    if [[ -f "$env_file" ]] && LC_ALL=C command grep -Eq '^DIAMOND_(SANDBOX|MAX_|GRACE_)' "$env_file"; then
        printf '%s\tskip\tneeds a limit the compiler would hit\n' "$name"
        exit 0
    fi
    env_args=()
    if [[ -f "$env_file" ]]; then
        while IFS= read -r line; do
            case "$line" in
                ''|DIAMOND_JIT*|DIAMOND_STRESS*|DIAMOND_TRACE*) ;;
                *) env_args+=("$line") ;;
            esac
        done < "$env_file"
    fi
    case_work="$work/$name"
    mkdir -p "$case_work"
    if ! reason="$(if [[ ${#env_args[@]} -gt 0 ]]; then export "${env_args[@]}"; fi; dump_both "tests/cases/$name.d6" "$case_work")"; then
        printf '%s\terror\t%s\n' "$name" "$(printf '%s' "$reason" | tr '\t\n' '  ' | sed "s#$PWD/##g" | cut -c1-240)"
        rm -rf "$case_work"
        exit 0
    fi
    identical=0 calls_differ=0 code_differs=0 one_sided=0 names=()
    while IFS=$'\t' read -r native self function; do
        case "$(classify "$case_work" "$native" "$self")" in
            identical) identical=$((identical + 1)) ;;
            code) code_differs=$((code_differs + 1)) ;;
            calls)
                calls_differ=$((calls_differ + 1))
                names+=("$function")
                ;;
            *)
                one_sided=$((one_sided + 1))
                names+=("$function (one side)")
                ;;
        esac
    done < <(pair_sections "$case_work" "$first")
    names_text="$(printf '%s, ' ${names[@]+"${names[@]}"})"
    printf '%s\t%s\t%s\t%s\t%s\t%s\n' "$name" "$identical" "$calls_differ" "$code_differs" \
        "$one_sided" "${names_text%, }"
    rm -rf "$case_work"
    exit 0
fi

[[ -x "$diamond" ]] || { echo "self_host_bytecode_diff: build $diamond first" >&2; exit 1; }
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
first="$(prelude_sections "$work")" || {
    echo "self_host_bytecode_diff: an empty program doesn't compile in both (above)" >&2
    exit 1
}
first=$((first + 1))

case "${1:-}" in
    --prelude)
        # Every prelude section, the top level included.
        report "$work/prelude" 2 "${2:-}"
        ;;
    --survey)
        # Programs that require_cut need the repository's cuts installed, as tests/run.sh does.
        bash tools/install_local_cuts.sh . > /dev/null
        output="${2:-/dev/stdout}"
        find tests/cases -maxdepth 1 -name '*.expected' -printf '%f\n' | sed 's/\.expected$//' | sort |
            xargs -P "${SURVEY_JOBS:-5}" -I{} "$0" --case {} "$work" "$first" | sort > "$output"
        ;;
    ''|-h|--help)
        sed -n '2,/^set /p' "$0" | sed '$d; s/^# \{0,1\}//'
        [[ -n "${1:-}" ]]
        ;;
    *)
        [[ -f "$1" ]] || { echo "self_host_bytecode_diff: no such file: $1" >&2; exit 1; }
        dump_both "$1" "$work/program" || exit 1
        report "$work/program" "$first" "${2:-}"
        ;;
esac
