/* `facet new <kind> <path>`: creates a runnable, tested project skeleton.
 * The templates live in tools/new_templates/ and are #embed'ed here, so
 * an installed facet needs no source checkout. Every project's tests use
 * the minitest cut, declared in Cutfile.dev so that it never becomes
 * a runtime dependency of a published library. */
#define _XOPEN_SOURCE 700
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#include "facet_internal.h"

#include <time.h>

static constexpr unsigned char DEV_CUT[] = {
#if defined(__has_embed)
#embed "new_templates/common/Cutfile.dev" suffix(,)
#else
#include "tools/new_templates/common/Cutfile.dev.inc"
#endif
    0
};
static constexpr unsigned char TEST_SH[] = {
#if defined(__has_embed)
#embed "new_templates/common/test.sh" suffix(,)
#else
#include "tools/new_templates/common/test.sh.inc"
#endif
    0
};
static constexpr unsigned char APP_GITIGNORE[] = {
#if defined(__has_embed)
#embed "new_templates/common/gitignore_app" suffix(,)
#else
#include "tools/new_templates/common/gitignore_app.inc"
#endif
    0
};
static constexpr unsigned char CLI_MAIN[] = {
#if defined(__has_embed)
#embed "new_templates/cli/main.d6" suffix(,)
#else
#include "tools/new_templates/cli/main.d6.inc"
#endif
    0
};
static constexpr unsigned char CLI_LIB[] = {
#if defined(__has_embed)
#embed "new_templates/cli/lib.d6" suffix(,)
#else
#include "tools/new_templates/cli/lib.d6.inc"
#endif
    0
};
static constexpr unsigned char CLI_TEST[] = {
#if defined(__has_embed)
#embed "new_templates/cli/test.d6" suffix(,)
#else
#include "tools/new_templates/cli/test.d6.inc"
#endif
    0
};
static constexpr unsigned char CLI_CUT[] = {
#if defined(__has_embed)
#embed "new_templates/cli/Cutfile" suffix(,)
#else
#include "tools/new_templates/cli/Cutfile.inc"
#endif
    0
};
static constexpr unsigned char CLI_README[] = {
#if defined(__has_embed)
#embed "new_templates/cli/README.md" suffix(,)
#else
#include "tools/new_templates/cli/README.md.inc"
#endif
    0
};
static constexpr unsigned char WEB_MAIN[] = {
#if defined(__has_embed)
#embed "new_templates/web/main.d6" suffix(,)
#else
#include "tools/new_templates/web/main.d6.inc"
#endif
    0
};
static constexpr unsigned char WEB_LIB[] = {
#if defined(__has_embed)
#embed "new_templates/web/lib.d6" suffix(,)
#else
#include "tools/new_templates/web/lib.d6.inc"
#endif
    0
};
static constexpr unsigned char WEB_TEST[] = {
#if defined(__has_embed)
#embed "new_templates/web/test.d6" suffix(,)
#else
#include "tools/new_templates/web/test.d6.inc"
#endif
    0
};
static constexpr unsigned char WEB_CUT[] = {
#if defined(__has_embed)
#embed "new_templates/web/Cutfile" suffix(,)
#else
#include "tools/new_templates/web/Cutfile.inc"
#endif
    0
};
static constexpr unsigned char WEB_README[] = {
#if defined(__has_embed)
#embed "new_templates/web/README.md" suffix(,)
#else
#include "tools/new_templates/web/README.md.inc"
#endif
    0
};
static constexpr unsigned char GRAPHQL_MAIN[] = {
#if defined(__has_embed)
#embed "new_templates/graphql/main.d6" suffix(,)
#else
#include "tools/new_templates/graphql/main.d6.inc"
#endif
    0
};
static constexpr unsigned char GRAPHQL_LIB[] = {
#if defined(__has_embed)
#embed "new_templates/graphql/lib.d6" suffix(,)
#else
#include "tools/new_templates/graphql/lib.d6.inc"
#endif
    0
};
static constexpr unsigned char GRAPHQL_SCHEMA[] = {
#if defined(__has_embed)
#embed "new_templates/graphql/schema.graphql" suffix(,)
#else
#include "tools/new_templates/graphql/schema.graphql.inc"
#endif
    0
};
static constexpr unsigned char GRAPHQL_TEST[] = {
#if defined(__has_embed)
#embed "new_templates/graphql/test.d6" suffix(,)
#else
#include "tools/new_templates/graphql/test.d6.inc"
#endif
    0
};
static constexpr unsigned char GRAPHQL_CUT[] = {
#if defined(__has_embed)
#embed "new_templates/graphql/Cutfile" suffix(,)
#else
#include "tools/new_templates/graphql/Cutfile.inc"
#endif
    0
};
static constexpr unsigned char GRAPHQL_README[] = {
#if defined(__has_embed)
#embed "new_templates/graphql/README.md" suffix(,)
#else
#include "tools/new_templates/graphql/README.md.inc"
#endif
    0
};
static constexpr unsigned char GRAPHQL_AUTH_MAIN[] = {
#if defined(__has_embed)
#embed "new_templates/graphql_auth/main.d6" suffix(,)
#else
#include "tools/new_templates/graphql_auth/main.d6.inc"
#endif
    0
};
static constexpr unsigned char GRAPHQL_AUTH_LIB[] = {
#if defined(__has_embed)
#embed "new_templates/graphql_auth/lib.d6" suffix(,)
#else
#include "tools/new_templates/graphql_auth/lib.d6.inc"
#endif
    0
};
static constexpr unsigned char GRAPHQL_AUTH_SCHEMA[] = {
#if defined(__has_embed)
#embed "new_templates/graphql_auth/schema.graphql" suffix(,)
#else
#include "tools/new_templates/graphql_auth/schema.graphql.inc"
#endif
    0
};
static constexpr unsigned char GRAPHQL_AUTH_TEST[] = {
#if defined(__has_embed)
#embed "new_templates/graphql_auth/test.d6" suffix(,)
#else
#include "tools/new_templates/graphql_auth/test.d6.inc"
#endif
    0
};
static constexpr unsigned char GRAPHQL_AUTH_CUT[] = {
#if defined(__has_embed)
#embed "new_templates/graphql_auth/Cutfile" suffix(,)
#else
#include "tools/new_templates/graphql_auth/Cutfile.inc"
#endif
    0
};
static constexpr unsigned char GRAPHQL_AUTH_README[] = {
#if defined(__has_embed)
#embed "new_templates/graphql_auth/README.md" suffix(,)
#else
#include "tools/new_templates/graphql_auth/README.md.inc"
#endif
    0
};
static constexpr unsigned char TCP_MAIN[] = {
#if defined(__has_embed)
#embed "new_templates/tcp/main.d6" suffix(,)
#else
#include "tools/new_templates/tcp/main.d6.inc"
#endif
    0
};
static constexpr unsigned char TCP_LIB[] = {
#if defined(__has_embed)
#embed "new_templates/tcp/lib.d6" suffix(,)
#else
#include "tools/new_templates/tcp/lib.d6.inc"
#endif
    0
};
static constexpr unsigned char TCP_TEST[] = {
#if defined(__has_embed)
#embed "new_templates/tcp/test.d6" suffix(,)
#else
#include "tools/new_templates/tcp/test.d6.inc"
#endif
    0
};
static constexpr unsigned char TCP_CUT[] = {
#if defined(__has_embed)
#embed "new_templates/tcp/Cutfile" suffix(,)
#else
#include "tools/new_templates/tcp/Cutfile.inc"
#endif
    0
};
static constexpr unsigned char TCP_README[] = {
#if defined(__has_embed)
#embed "new_templates/tcp/README.md" suffix(,)
#else
#include "tools/new_templates/tcp/README.md.inc"
#endif
    0
};
static constexpr unsigned char UDP_MAIN[] = {
#if defined(__has_embed)
#embed "new_templates/udp/main.d6" suffix(,)
#else
#include "tools/new_templates/udp/main.d6.inc"
#endif
    0
};
static constexpr unsigned char UDP_LIB[] = {
#if defined(__has_embed)
#embed "new_templates/udp/lib.d6" suffix(,)
#else
#include "tools/new_templates/udp/lib.d6.inc"
#endif
    0
};
static constexpr unsigned char UDP_TEST[] = {
#if defined(__has_embed)
#embed "new_templates/udp/test.d6" suffix(,)
#else
#include "tools/new_templates/udp/test.d6.inc"
#endif
    0
};
static constexpr unsigned char UDP_CUT[] = {
#if defined(__has_embed)
#embed "new_templates/udp/Cutfile" suffix(,)
#else
#include "tools/new_templates/udp/Cutfile.inc"
#endif
    0
};
static constexpr unsigned char UDP_README[] = {
#if defined(__has_embed)
#embed "new_templates/udp/README.md" suffix(,)
#else
#include "tools/new_templates/udp/README.md.inc"
#endif
    0
};
static constexpr unsigned char LIB_LIB[] = {
#if defined(__has_embed)
#embed "new_templates/lib/lib.d6" suffix(,)
#else
#include "tools/new_templates/lib/lib.d6.inc"
#endif
    0
};
static constexpr unsigned char LIB_TEST[] = {
#if defined(__has_embed)
#embed "new_templates/lib/test.d6" suffix(,)
#else
#include "tools/new_templates/lib/test.d6.inc"
#endif
    0
};
static constexpr unsigned char LIB_CUT[] = {
#if defined(__has_embed)
#embed "new_templates/lib/Cutfile" suffix(,)
#else
#include "tools/new_templates/lib/Cutfile.inc"
#endif
    0
};
static constexpr unsigned char LIB_README[] = {
#if defined(__has_embed)
#embed "new_templates/lib/README.md" suffix(,)
#else
#include "tools/new_templates/lib/README.md.inc"
#endif
    0
};
static constexpr unsigned char LIB_LICENSE[] = {
#if defined(__has_embed)
#embed "new_templates/lib/LICENSE" suffix(,)
#else
#include "tools/new_templates/lib/LICENSE.inc"
#endif
    0
};
static constexpr unsigned char LIB_GITIGNORE[] = {
#if defined(__has_embed)
#embed "new_templates/lib/gitignore" suffix(,)
#else
#include "tools/new_templates/lib/gitignore.inc"
#endif
    0
};

static constexpr unsigned char DATABASE_LIB[] = {
#if defined(__has_embed)
#embed "new_templates/database/lib.d6" suffix(,)
#else
#include "tools/new_templates/database/lib.d6.inc"
#endif
    0
};
static constexpr unsigned char DATABASE_TEST[] = {
#if defined(__has_embed)
#embed "new_templates/database/test.d6" suffix(,)
#else
#include "tools/new_templates/database/test.d6.inc"
#endif
    0
};
static constexpr unsigned char DATABASE_SQLITE[] = {
#if defined(__has_embed)
#embed "new_templates/database/sqlite.json" suffix(,)
#else
#include "tools/new_templates/database/sqlite.json.inc"
#endif
    0
};
static constexpr unsigned char DATABASE_SERVER[] = {
#if defined(__has_embed)
#embed "new_templates/database/server.json" suffix(,)
#else
#include "tools/new_templates/database/server.json.inc"
#endif
    0
};
static constexpr unsigned char DATABASE_README[] = {
#if defined(__has_embed)
#embed "new_templates/database/README.md" suffix(,)
#else
#include "tools/new_templates/database/README.md.inc"
#endif
    0
};
/* One generated file. `path` may contain {{name}}; `raw` files are
 * copied without placeholder substitution. */
typedef struct NewFile {
    const char *path;
    const unsigned char *text;
    bool raw;
    bool executable;
} NewFile;

#define COMMON_FILES                                                  \
    {"test.sh", TEST_SH, true, true},                                 \
    {"Cutfile.dev", DEV_CUT, true, false}

static const NewFile CLI_FILES[] = {
    {"Cutfile", CLI_CUT, false, false}, {"README.md", CLI_README, false, false},
    {".gitignore", APP_GITIGNORE, false, false}, {"main.d6", CLI_MAIN, false, false},
    {"lib/{{name}}.d6", CLI_LIB, false, false},
    {"test/{{name}}_test.d6", CLI_TEST, false, false}, COMMON_FILES,
};
static const NewFile WEB_FILES[] = {
    {"Cutfile", WEB_CUT, false, false}, {"README.md", WEB_README, false, false},
    {".gitignore", APP_GITIGNORE, false, false}, {"main.d6", WEB_MAIN, false, false},
    {"lib/{{name}}.d6", WEB_LIB, false, false},
    {"test/{{name}}_test.d6", WEB_TEST, false, false}, COMMON_FILES,
};
static const NewFile GRAPHQL_FILES[] = {
    {"Cutfile", GRAPHQL_CUT, false, false}, {"README.md", GRAPHQL_README, false, false},
    {".gitignore", APP_GITIGNORE, false, false}, {"main.d6", GRAPHQL_MAIN, false, false},
    {"lib/{{name}}.d6", GRAPHQL_LIB, false, false},
    {"lib/schema.graphql", GRAPHQL_SCHEMA, false, false},
    {"test/{{name}}_test.d6", GRAPHQL_TEST, false, false}, COMMON_FILES,
};
/* `facet new graphql --auth`: the same project with accounts through heimdall. */
static const NewFile GRAPHQL_AUTH_FILES[] = {
    {"Cutfile", GRAPHQL_AUTH_CUT, false, false}, {"README.md", GRAPHQL_AUTH_README, false, false},
    {".gitignore", APP_GITIGNORE, false, false}, {"main.d6", GRAPHQL_AUTH_MAIN, false, false},
    {"lib/{{name}}.d6", GRAPHQL_AUTH_LIB, false, false},
    {"lib/schema.graphql", GRAPHQL_AUTH_SCHEMA, false, false},
    {"test/{{name}}_test.d6", GRAPHQL_AUTH_TEST, false, false}, COMMON_FILES,
};
static const NewFile TCP_FILES[] = {
    {"Cutfile", TCP_CUT, false, false}, {"README.md", TCP_README, false, false},
    {".gitignore", APP_GITIGNORE, false, false}, {"main.d6", TCP_MAIN, false, false},
    {"lib/{{name}}.d6", TCP_LIB, false, false},
    {"test/{{name}}_test.d6", TCP_TEST, false, false}, COMMON_FILES,
};
static const NewFile UDP_FILES[] = {
    {"Cutfile", UDP_CUT, false, false}, {"README.md", UDP_README, false, false},
    {".gitignore", APP_GITIGNORE, false, false}, {"main.d6", UDP_MAIN, false, false},
    {"lib/{{name}}.d6", UDP_LIB, false, false},
    {"test/{{name}}_test.d6", UDP_TEST, false, false}, COMMON_FILES,
};
static const NewFile LIB_FILES[] = {
    {"Cutfile", LIB_CUT, false, false}, {"README.md", LIB_README, false, false},
    {"LICENSE", LIB_LICENSE, false, false}, {".gitignore", LIB_GITIGNORE, false, false},
    {"lib/{{name}}.d6", LIB_LIB, false, false},
    {"test/{{name}}_test.d6", LIB_TEST, false, false}, COMMON_FILES,
};

/* Names a web project cannot take: its dependency cuts, the classes
 * they define, and the class its template defines (`Pages`). */
static const char *const WEB_RESERVED[] = {
    "gremlin", "rack", "http", "logger",
    "GremlinShutdown", "NonblockingConnection", "ContentNegotiation", "Cors",
    "RackChain", "RackHeaders", "RateLimit", "SecurityHeaders", "StaticFiles", "HeadAsGet",
    "HttpRequestError", "HttpSession", "Logger", "Logging", "RequestLogging", "Router", "Pages", nullptr,
};

/* A GraphQL project adds the graphql cut and the classes its template
 * defines beside the project's own: a project named `note` would make
 * `class Note` collide with the template's `struct Note`. */
static const char *const GRAPHQL_RESERVED[] = {
    "gremlin", "rack", "http", "logger", "graphql",
    "GremlinShutdown", "NonblockingConnection", "ContentNegotiation", "Cors",
    "RackChain", "RackHeaders", "RateLimit", "SecurityHeaders", "StaticFiles", "HeadAsGet",
    "HttpRequestError", "HttpSession", "Logger", "Logging", "RequestLogging", "Router",
    "GraphQL", "Note", "NoteStore", "QueryResolvers", "MutationResolvers",
    /* --auth adds heimdall, mjolnir, arel and the SQLite driver, and these classes of its own. */
    "heimdall", "mjolnir", "arel", "sqlite3", "ffi", "Heimdall", "Mjolnir", "Arel",
    "AppState", "SessionResolvers", "UserResolvers", nullptr,
};

static const struct {
    const char *kind;
    const char *summary;
    const NewFile *files;
    size_t file_count;
    const char *const *reserved;
} KINDS[] = {
    {"cli", "command-line program", CLI_FILES, sizeof CLI_FILES / sizeof CLI_FILES[0], nullptr},
    {"web", "web application (gremlin + rack)", WEB_FILES,
     sizeof WEB_FILES / sizeof WEB_FILES[0], WEB_RESERVED},
    {"graphql", "GraphQL API (schema-first GraphQL::App, served by gremlin)", GRAPHQL_FILES,
     sizeof GRAPHQL_FILES / sizeof GRAPHQL_FILES[0], GRAPHQL_RESERVED},
    {"tcp", "line-based TCP server", TCP_FILES, sizeof TCP_FILES / sizeof TCP_FILES[0], nullptr},
    {"udp", "UDP server", UDP_FILES, sizeof UDP_FILES / sizeof UDP_FILES[0], nullptr},
    {"lib", "library cut to publish", LIB_FILES, sizeof LIB_FILES / sizeof LIB_FILES[0], nullptr},
};

/* The project's module is the CamelCase form of its name, so a name whose
 * CamelCase form is a built-in namespace, type, prelude or error class
 * would shadow it (`module File` hides File.open), and the minitest
 * cut's classes would be defined twice. tests/facet_new_test.sh re-derives this
 * list from the compiler and lib/ sources. */
static const char *const RESERVED[] = {
    /* builtin_namespace_calls (src/compiler_names.c) */
    "Fiber", "File", "Dir", "Regexp", "Tensor", "Time", "Process", "BCrypt",
    "Cipher", "Gzip", "Zlib", "Base64", "SecureRandom", "Digest", "SemVer", "ProgramBuilder",
    "Thread", "Channel", "Supervisor", "Array", "Signal",
    /* built-in type names (src/compiler.c) */
    "Int", "Float", "String", "Bool", "Nil", "Hash", "Callable", "Sized", "Symbol",
    /* built-in classes (src/compiler_program.c) */
    "Exception", "StandardError", "RuntimeError", "TypeError", "ArgumentError",
    "IndexError", "ZeroDivisionError", "RangeError", "SystemStackError",
    "FiberError", "RegexpError", "WouldBlockError", "ThreadError",
    "NoMethodError", "SupervisorError", "SandboxError", "ResourceLimitError",
    "FrozenError",
    /* lib/core.d6 and lib/core/ */
    "Comparable", "Enumerable", "LazyEnumerator", "MatchData", "Math", "Range",
    "StandardStream", "StringBuilder", "URI",
    /* the minitest cut (lib/minitest.d6) */
    "Minitest", "AssertionError", "Skip", nullptr,
};

/* `-d ADAPTER`: files added to any kind but lib, whose users choose their own database.
 * graphql --auth keeps its accounts in SQLite, so it takes no other. */
static const NewFile DATABASE_FILES[] = {
    {"lib/database.d6", DATABASE_LIB, false, false},
    {"test/database_test.d6", DATABASE_TEST, false, false},
};
static const struct {
    const char *flag;
    const char *adapter; /* database_config's name for it */
    const char *driver;  /* the cut with its driver */
    const char *name;
    const char *port;    /* null for SQLite, which has no server */
} DATABASES[] = {
    {"sqlite3", "sqlite3", "sqlite3", "SQLite", nullptr},
    {"sqlite", "sqlite3", "sqlite3", "SQLite", nullptr},
    {"postgresql", "postgresql", "postgresql", "PostgreSQL", "5432"},
    {"postgres", "postgresql", "postgresql", "PostgreSQL", "5432"},
    {"mysql", "mysql", "mysql", "MySQL", "3306"},
    {"mariadb", "mariadb", "mysql", "MariaDB", "3306"},
};
static constexpr size_t DATABASE_COUNT = sizeof DATABASES / sizeof DATABASES[0];
/* The Cutfile lines of a project with a database; %s is its driver. */
#define DATABASE_CUTS \
    "\"database_config\": {\"registry\": \"https://cuts.rolld6.codes\", \"version\": \"^0.2.6\"},\n" \
    "    \"%s\": {\"registry\": \"https://cuts.rolld6.codes\", \"version\": \"^1.0.0\"}"
static const char *const DATABASE_RESERVED[] = {
    "database", "database_config", "sqlite3", "postgresql", "mysql", "ffi",
    "Database", "DatabaseConfig", nullptr,
};

static bool in_list(const char *const *list, const char *name) {
    for (; list != nullptr && *list != nullptr; list++)
        if (strcmp(*list, name) == 0) return true;
    return false;
}

/* my_app -> MyApp. The name is already lowercase ASCII, digits and
 * underscores starting with a letter, so the result is a constant name. */
static void camel_case(const char *name, char *out, size_t out_size) {
    size_t length = 0;
    bool upper = true;
    for (; *name != '\0' && length + 1 < out_size; name++) {
        if (*name == '_') {
            upper = true;
            continue;
        }
        out[length++] = upper ? (char)toupper((unsigned char)*name) : *name;
        upper = false;
    }
    out[length] = '\0';
}

/* A maintainer value from git config goes inside a manifest string
 * literal, so it must be plain printable ASCII with no quote, backslash
 * or interpolation; anything else falls back to a placeholder. */
static bool manifest_safe(const char *text, size_t max_length) {
    const size_t length = strlen(text);
    if (length == 0 || length > max_length || text[0] == ' ' || text[length - 1] == ' ')
        return false;
    for (const char *c = text; *c != '\0'; c++)
        if (*c < 0x20 || *c > 0x7e || *c == '"' || *c == '\\' || *c == '#')
            return false;
    return true;
}

static bool git_config(const char *key, char *out, size_t out_size) {
    char *argv[] = {"git", "config", "--get", (char *)key, nullptr};
    char error[256];
    return run_git_capture(argv, "reading git config", out, out_size, error, sizeof error);
}

typedef struct NewValues {
    const char *name;
    char camel[FACET_MAX_NAME];
    char year[16];
    char maintainer[96];
    char contact[224];
    /* Empty without -d. */
    char cuts[512];
    char more_cuts[512];
    const char *database_ignore;
    const char *adapter;
    const char *driver;
    const char *port;
    const char *database_name;
    const char *database_note;
    char database_readme[1024];
} NewValues;

static const char *placeholder_value(const NewValues *values, const char *key,
                                     size_t key_length) {
    const struct {
        const char *key;
        const char *value;
    } known[] = {
        {"name", values->name}, {"Name", values->camel}, {"year", values->year},
        {"maintainer", values->maintainer}, {"contact", values->contact},
        {"cuts", values->cuts}, {"more_cuts", values->more_cuts},
        {"database_ignore", values->database_ignore}, {"adapter", values->adapter},
        {"driver", values->driver},
        {"port", values->port}, {"database_name", values->database_name},
        {"database_note", values->database_note}, {"database_readme", values->database_readme},
    };
    for (size_t index = 0; index < sizeof known / sizeof known[0]; index++)
        if (strlen(known[index].key) == key_length && memcmp(known[index].key, key, key_length) == 0)
            return known[index].value;
    return nullptr;
}

/* Writes text to file, replacing each {{key}} with its value. */
static bool write_substituted(FILE *file, const char *text, const NewValues *values) {
    while (*text != '\0') {
        const char *open = strstr(text, "{{");
        const char *close = open != nullptr ? strstr(open + 2, "}}") : nullptr;
        const char *value = close != nullptr
            ? placeholder_value(values, open + 2, (size_t)(close - open - 2)) : nullptr;
        if (value == nullptr) {
            /* Step past one brace only, so "{{{name}}" still substitutes. */
            const size_t span = open != nullptr ? (size_t)(open - text) + 1 : strlen(text);
            if (fwrite(text, 1, span, file) != span) return false;
            text += span;
            continue;
        }
        const size_t span = (size_t)(open - text);
        if (fwrite(text, 1, span, file) != span || fputs(value, file) < 0) return false;
        text = close + 2;
    }
    return true;
}

static bool substitute(const char *pattern, const NewValues *values, char *out,
                            size_t out_size) {
    FILE *file = fmemopen(out, out_size, "w");
    if (file == nullptr) return false;
    const bool ok = write_substituted(file, pattern, values) && fputc('\0', file) != EOF;
    return fclose(file) == 0 && ok;
}

static bool write_new_file(const char *root, const NewFile *spec, const NewValues *values,
                           char *error, size_t error_size) {
    char relative[FACET_MAX_PATH];
    char path[FACET_MAX_PATH];
    if (!substitute(spec->path, values, relative, sizeof relative) ||
        snprintf(path, sizeof path, "%s/%s", root, relative) >= (int)sizeof path) {
        (void)snprintf(error, error_size, "path for '%s' is too long", spec->path);
        return false;
    }
    const int fd = open(path, O_WRONLY | O_CREAT | O_EXCL, spec->executable ? 0755 : 0644);
    FILE *file = fd < 0 ? nullptr : fdopen(fd, "wb");
    if (file == nullptr) {
        if (fd >= 0) close(fd);
        (void)snprintf(error, error_size, "cannot create '%s': %s", path, strerror(errno));
        return false;
    }
    const char *text = (const char *)spec->text;
    bool ok = spec->raw ? fputs(text, file) >= 0 : write_substituted(file, text, values);
    if (fclose(file) != 0) ok = false;
    if (!ok) (void)snprintf(error, error_size, "cannot write '%s': %s", path, strerror(errno));
    return ok;
}

void print_new_kind_names(void) {
    for (size_t index = 0; index < sizeof KINDS / sizeof KINDS[0]; index++)
        fprintf(stderr, "%s%s", index == 0 ? "" : ", ", KINDS[index].kind);
}

static void print_new_usage(void) {
    fputs("usage: facet new <kind> <path> [--auth] [-d <adapter>]\n\nkinds:\n", stderr);
    for (size_t index = 0; index < sizeof KINDS / sizeof KINDS[0]; index++)
        fprintf(stderr, "  %-7s  %s\n", KINDS[index].kind, KINDS[index].summary);
    fputs("\n--auth (graphql only) adds accounts through heimdall: sign-up, sign-in, sessions,\n"
          "password reset, email verification and the @auth directive, on SQLite.\n"
          "\n-d, --database <adapter> (not lib) adds a connection to sqlite3, postgresql, mysql or\n"
          "mariadb: config/database.json, lib/database.d6 and a test for it.\n", stderr);
}

int cmd_new(int argc, char **argv) {
    /* Options may come before or after the path. */
    bool auth = false, valid = argc >= 4;
    const char *target = nullptr;
    const char *adapter = nullptr;
    for (int index = 3; valid && index < argc; index++) {
        const char *arg = argv[index];
        if (strcmp(arg, "--auth") == 0 && !auth) auth = true;
        else if ((strcmp(arg, "-d") == 0 || strcmp(arg, "--database") == 0) && adapter == nullptr &&
                 index + 1 < argc)
            adapter = argv[++index];
        else if (strncmp(arg, "--database=", 11) == 0 && adapter == nullptr) adapter = arg + 11;
        else if (target == nullptr && arg[0] != '-') target = arg;
        else valid = false;
    }
    if (!valid || target == nullptr) {
        print_new_usage();
        return 64;
    }
    size_t kind = 0;
    while (kind < sizeof KINDS / sizeof KINDS[0] && strcmp(KINDS[kind].kind, argv[2]) != 0)
        kind++;
    if (kind == sizeof KINDS / sizeof KINDS[0]) {
        fprintf(stderr, "facet: unknown project kind '%s'\n", argv[2]);
        print_new_usage();
        return 64;
    }
    if (auth && strcmp(argv[2], "graphql") != 0) {
        fprintf(stderr, "facet: --auth works only with `facet new graphql`\n");
        return 64;
    }
    size_t database = DATABASE_COUNT;
    if (adapter != nullptr) {
        database = 0;
        while (database < DATABASE_COUNT && strcmp(DATABASES[database].flag, adapter) != 0) database++;
        if (database == DATABASE_COUNT) {
            fprintf(stderr, "facet: unknown database '%s' (sqlite3, postgresql, mysql or mariadb)\n", adapter);
            return 64;
        }
        if (strcmp(argv[2], "lib") == 0) {
            fprintf(stderr, "facet: a lib project takes no --database: the program that uses it opens one\n");
            return 64;
        }
        if (auth && DATABASES[database].port != nullptr) {
            fprintf(stderr, "facet: --auth projects use SQLite; leave out --database\n");
            return 64;
        }
        /* An --auth project already opens its own SQLite file. */
        if (auth) database = DATABASE_COUNT;
    }
    const bool with_database = database < DATABASE_COUNT;
    const NewFile *files = auth ? GRAPHQL_AUTH_FILES : KINDS[kind].files;
    const size_t file_count = auth ? sizeof GRAPHQL_AUTH_FILES / sizeof GRAPHQL_AUTH_FILES[0]
                                   : KINDS[kind].file_count;

    /* The project name is the path's last component. */
    char root[FACET_MAX_PATH];
    if (snprintf(root, sizeof root, "%s", target) >= (int)sizeof root) {
        fprintf(stderr, "facet: path '%s' is too long\n", target);
        return 64;
    }
    size_t root_length = strlen(root);
    while (root_length > 1 && root[root_length - 1] == '/') root[--root_length] = '\0';
    const char *slash = strrchr(root, '/');
    NewValues values = {.name = slash != nullptr ? slash + 1 : root, .cuts = "", .more_cuts = "",
                        .database_ignore = ""};
    if (!publishable_name(values.name)) {
        fprintf(stderr,
                "facet: '%s' is not a valid project name: use lowercase ASCII letters, "
                "digits and underscores, starting with a letter\n", values.name);
        return 64;
    }
    camel_case(values.name, values.camel, sizeof values.camel);
    if (in_list(RESERVED, values.camel) || in_list(KINDS[kind].reserved, values.name) ||
        in_list(KINDS[kind].reserved, values.camel) ||
        (with_database && (in_list(DATABASE_RESERVED, values.name) ||
                           in_list(DATABASE_RESERVED, values.camel)))) {
        fprintf(stderr,
                "facet: '%s' would name the project's module %s, which a %s project "
                "already uses; choose another name\n", values.name, values.camel, argv[2]);
        return 64;
    }
    if (file_exists(root)) {
        fprintf(stderr, "facet: '%s' already exists\n", root);
        return 65;
    }

    const time_t now = time(nullptr);
    struct tm today;
    (void)snprintf(values.year, sizeof values.year, "%d",
                   gmtime_r(&now, &today) != nullptr ? today.tm_year + 1900 : 2026);
    bool placeholder_maintainer = false;
    if (strcmp(argv[2], "lib") == 0) {
        if (!git_config("user.name", values.maintainer, sizeof values.maintainer) ||
            !manifest_safe(values.maintainer, 80)) {
            (void)snprintf(values.maintainer, sizeof values.maintainer, "Your Name");
            placeholder_maintainer = true;
        }
        if (!git_config("user.email", values.contact, sizeof values.contact) ||
            !manifest_safe(values.contact, 200) || strchr(values.contact, '@') == nullptr ||
            strchr(values.contact, ' ') != nullptr) {
            (void)snprintf(values.contact, sizeof values.contact, "you@example.com");
            placeholder_maintainer = true;
        }
    }

    if (with_database) {
        const bool server = DATABASES[database].port != nullptr;
        values.adapter = DATABASES[database].adapter;
        values.driver = DATABASES[database].driver;
        (void)snprintf(values.cuts, sizeof values.cuts,
                       ",\n  \"dependencies\": {\n    " DATABASE_CUTS "\n  }", values.driver);
        (void)snprintf(values.more_cuts, sizeof values.more_cuts, ",\n    " DATABASE_CUTS, values.driver);
        values.port = server ? DATABASES[database].port : "";
        values.database_name = DATABASES[database].name;
        values.database_ignore = server ? "" : "# The SQLite database and its working files.\n*.db\n*.db-shm\n*.db-wal\n";
        values.database_note = server
            ? "`DATABASE_PASSWORD` holds the password. `test/database_test.d6` checks the connection, and is\n"
              "skipped while `DATABASE_PASSWORD` is unset."
            : "The database is a file made on first use. `test/database_test.d6` checks the connection.";
        if (!substitute((const char *)DATABASE_README, &values, values.database_readme,
                        sizeof values.database_readme)) {
            fprintf(stderr, "facet: project name '%s' is too long\n", values.name);
            return 64;
        }
    }

    char lib_dir[FACET_MAX_PATH], test_dir[FACET_MAX_PATH], config_dir[FACET_MAX_PATH];
    if (snprintf(lib_dir, sizeof lib_dir, "%s/lib", root) >= (int)sizeof lib_dir ||
        snprintf(test_dir, sizeof test_dir, "%s/test", root) >= (int)sizeof test_dir ||
        snprintf(config_dir, sizeof config_dir, "%s/config", root) >= (int)sizeof config_dir) {
        fprintf(stderr, "facet: path '%s' is too long\n", root);
        return 64;
    }
    if (mkdir(root, 0755) != 0) {
        fprintf(stderr, "facet: cannot create '%s': %s\n", root, strerror(errno));
        return 73;
    }
    char error[FACET_MAX_PATH + 128] = "";
    bool ok = mkdir(lib_dir, 0755) == 0 && mkdir(test_dir, 0755) == 0 &&
        (!with_database || mkdir(config_dir, 0755) == 0);
    if (!ok) (void)snprintf(error, sizeof error, "cannot create directories in '%s': %s",
                            root, strerror(errno));
    for (size_t index = 0; ok && index < file_count; index++)
        ok = write_new_file(root, &files[index], &values, error, sizeof error);
    if (with_database) {
        const NewFile config = {"config/database.json",
                                DATABASES[database].port != nullptr ? DATABASE_SERVER : DATABASE_SQLITE,
                                false, false};
        ok = ok && write_new_file(root, &config, &values, error, sizeof error);
        for (size_t index = 0; ok && index < sizeof DATABASE_FILES / sizeof DATABASE_FILES[0]; index++)
            ok = write_new_file(root, &DATABASE_FILES[index], &values, error, sizeof error);
    }
    if (!ok) {
        fprintf(stderr, "facet: %s\n", error);
        (void)remove_directory_recursive(root);
        return 73;
    }

    printf("facet: created %s%s %s in %s\n", argv[2], auth ? " (with accounts)" : "", values.name, root);
    if (with_database) printf("facet: config/database.json connects it to %s\n", values.database_name);
    if (placeholder_maintainer)
        printf("facet: set the maintainer in Cutfile and LICENSE "
               "(git config user.name/user.email were not usable)\n");
    printf("\n  cd %s\n", root);
    printf("  facet install\n");
    printf("  bash test.sh\n");
    if (strcmp(argv[2], "lib") != 0) printf("  d6 main.d6\n");
    return 0;
}
