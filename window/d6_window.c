/* d6-window: one desktop window holding a web view, driven by a d6 program.
 *
 * The `window` cut starts this helper and talks to it over its standard
 * streams, one JSON object per line. The d6 program owns everything else, so
 * the VM never shares its thread with a GUI toolkit, and d6 itself links no
 * GUI libraries.
 *
 * Lines read on standard input (each an object with an "op"):
 *   {"op": "title", "title": "..."}            set the window title
 *   {"op": "size", "width": W, "height": H}    set the window size
 *   {"op": "url", "url": "..."}                load a page
 *   {"op": "html", "html": "...", "base": "..."}  load HTML, "base" optional
 *   {"op": "eval", "js": "..."}                run JavaScript in the page
 *   {"op": "devtools"}                         enable the web inspector
 *   {"op": "show"}                             show the window
 *   {"op": "close"}                            close the window and exit
 *
 * Lines written to standard output (each an object with an "event"):
 *   {"event": "call", "id": N, "name": "...", "args": [...]}   from d6.call
 *   {"event": "loaded", "url": "..."}                         a page finished loading
 *   {"event": "closed"}                                       the window closed
 *
 * The page gets `window.d6`:
 *   d6.call(name, ...args)  a Promise of what the bound d6 function returns
 *   d6.on(name, fn)         runs fn(data) for each Window#emit(name, data)
 *
 * Only the app's own top page gets the bridge: a page in a frame can't call d6,
 * and following a link elsewhere opens it in the system browser instead. End
 * of input (the d6 program exited) closes the window.
 */

#include <gio/gunixinputstream.h>
#include <gtk/gtk.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <sys/random.h>
#include <webkit/webkit.h>

/* Called with the key that marks a message as this script's. WebKit gives every frame the message
 * handler, other sites' included, but only the top frame gets this script. It keeps what it calls,
 * so a page that replaces them later doesn't see the key. */
static const char *BRIDGE_SCRIPT =
    "((key) => {\n"
    "  if (window.d6) return;\n"
    "  const handler = window.webkit.messageHandlers.d6;\n"
    "  const send = handler.postMessage.bind(handler);\n"
    "  const stringify = JSON.stringify;\n"
    "  let next = 1;\n"
    "  const pending = new Map();\n"
    "  const listeners = new Map();\n"
    "  const post = (message) => send(key + stringify(message));\n"
    "  window.d6 = Object.freeze({\n"
    "    call(name, ...args) {\n"
    "      return new Promise((resolve, reject) => {\n"
    "        const id = next++;\n"
    "        pending.set(id, {resolve, reject});\n"
    "        post({event: 'call', id, name: String(name), args});\n"
    "      });\n"
    "    },\n"
    "    on(name, listener) {\n"
    "      if (!listeners.has(name)) listeners.set(name, []);\n"
    "      listeners.get(name).push(listener);\n"
    "    },\n"
    "    _settle(id, ok, value) {\n"
    "      const waiter = pending.get(id);\n"
    "      if (!waiter) return;\n"
    "      pending.delete(id);\n"
    "      if (ok) waiter.resolve(value); else waiter.reject(new Error(value));\n"
    "    },\n"
    "    _emit(name, data) {\n"
    "      for (const listener of listeners.get(name) || []) listener(data);\n"
    "    },\n"
    "  });\n"
    "})";

#define KEY_LENGTH 32

typedef struct {
    GMainLoop *loop;
    GtkWindow *window;
    WebKitWebView *view;
    GDataInputStream *input;
    /* scheme://host:port of the app's own pages; NULL until a page loads. */
    char *origin;
    /* What the bridge puts in front of its messages. */
    char key[KEY_LENGTH + 1];
    gboolean closed;
} App;

/* scheme://host:port of uri, or NULL when it has none (about:, data:). */
static char *origin_of(const char *uri) {
    GUri *parsed = g_uri_parse(uri, G_URI_FLAGS_NONE, NULL);
    if (parsed == NULL) return NULL;
    const char *host = g_uri_get_host(parsed);
    char *origin = NULL;
    if (host != NULL && host[0] != '\0') {
        origin = g_strdup_printf("%s://%s:%d", g_uri_get_scheme(parsed), host, g_uri_get_port(parsed));
    } else if (g_strcmp0(g_uri_get_scheme(parsed), "file") == 0) {
        origin = g_strdup("file://");
    }
    g_uri_unref(parsed);
    return origin;
}

static void set_origin(App *app, const char *uri) {
    g_free(app->origin);
    app->origin = uri == NULL ? NULL : origin_of(uri);
}

static void write_line(const char *json) {
    fputs(json, stdout);
    fputc('\n', stdout);
    fflush(stdout);
}

/* Appends text to out as a JSON string literal. */
static void append_json_string(GString *out, const char *text) {
    g_string_append_c(out, '"');
    for (const unsigned char *at = (const unsigned char *)text; *at != '\0'; at++) {
        switch (*at) {
        case '"': g_string_append(out, "\\\""); break;
        case '\\': g_string_append(out, "\\\\"); break;
        case '\n': g_string_append(out, "\\n"); break;
        case '\r': g_string_append(out, "\\r"); break;
        case '\t': g_string_append(out, "\\t"); break;
        default:
            if (*at < 0x20) {
                g_string_append_printf(out, "\\u%04x", *at);
            } else {
                g_string_append_c(out, (char)*at);
            }
        }
    }
    g_string_append_c(out, '"');
}

/* Writes {"event": name} plus one optional string field. */
static void write_event(const char *name, const char *key, const char *value) {
    GString *event = g_string_new("{\"event\":");
    append_json_string(event, name);
    if (key != NULL) {
        g_string_append_c(event, ',');
        append_json_string(event, key);
        g_string_append_c(event, ':');
        append_json_string(event, value == NULL ? "" : value);
    }
    g_string_append_c(event, '}');
    write_line(event->str);
    g_string_free(event, TRUE);
}

/* The ops d6 sends are flat JSON objects whose values are strings, numbers,
 * Bools or null, so this small reader is all the helper needs. (A JSCContext
 * would parse them too, but creating one in this process stops WebKit's
 * pages from loading.) It fills fields with each key and its value as text,
 * strings unescaped, and returns false on anything else. */
static gboolean skip_space(const char **at) {
    while (**at == ' ' || **at == '\t' || **at == '\r' || **at == '\n') (*at)++;
    return **at != '\0';
}

static void append_utf8(GString *out, gunichar code) {
    char buffer[6];
    g_string_append_len(out, buffer, g_unichar_to_utf8(code, buffer));
}

static gboolean read_hex4(const char *at, gunichar *code) {
    *code = 0;
    for (int i = 0; i < 4; i++) {
        int digit = g_ascii_xdigit_value(at[i]);
        if (digit < 0) return FALSE;
        *code = *code * 16 + (gunichar)digit;
    }
    return TRUE;
}

static char *read_json_string(const char **at) {
    if (**at != '"') return NULL;
    (*at)++;
    GString *out = g_string_new(NULL);
    while (**at != '"') {
        char c = **at;
        if (c == '\0') goto fail;
        (*at)++;
        if (c != '\\') {
            g_string_append_c(out, c);
            continue;
        }
        char escape = **at;
        (*at)++;
        switch (escape) {
        case '"': g_string_append_c(out, '"'); break;
        case '\\': g_string_append_c(out, '\\'); break;
        case '/': g_string_append_c(out, '/'); break;
        case 'b': g_string_append_c(out, '\b'); break;
        case 'f': g_string_append_c(out, '\f'); break;
        case 'n': g_string_append_c(out, '\n'); break;
        case 'r': g_string_append_c(out, '\r'); break;
        case 't': g_string_append_c(out, '\t'); break;
        case 'u': {
            gunichar code;
            if (!read_hex4(*at, &code)) goto fail;
            *at += 4;
            gunichar low;
            if (code >= 0xD800 && code < 0xDC00 && (*at)[0] == '\\' && (*at)[1] == 'u' &&
                read_hex4(*at + 2, &low) && low >= 0xDC00 && low < 0xE000) {
                code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
                *at += 6;
            }
            append_utf8(out, code);
            break;
        }
        default: goto fail;
        }
    }
    (*at)++;
    return g_string_free(out, FALSE);
fail:
    g_string_free(out, TRUE);
    return NULL;
}

static GHashTable *read_flat_object(const char *line) {
    GHashTable *fields = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
    const char *at = line;
    if (!skip_space(&at) || *at != '{') goto fail;
    at++;
    if (!skip_space(&at)) goto fail;
    if (*at == '}') return fields;
    for (;;) {
        if (!skip_space(&at)) goto fail;
        char *key = read_json_string(&at);
        if (key == NULL) goto fail;
        if (!skip_space(&at) || *at != ':') {
            g_free(key);
            goto fail;
        }
        at++;
        skip_space(&at);
        char *value = NULL;
        if (*at == '"') {
            value = read_json_string(&at);
        } else {
            const char *start = at;
            while (*at != '\0' && *at != ',' && *at != '}' && *at != ' ') at++;
            if (at > start) value = g_strndup(start, (gsize)(at - start));
        }
        if (value == NULL) {
            g_free(key);
            goto fail;
        }
        g_hash_table_replace(fields, key, value);
        if (!skip_space(&at)) goto fail;
        if (*at == '}') return fields;
        if (*at != ',') goto fail;
        at++;
    }
fail:
    g_hash_table_unref(fields);
    return NULL;
}

static void close_app(App *app) {
    if (app->closed) return;
    app->closed = TRUE;
    write_event("closed", NULL, NULL);
    g_main_loop_quit(app->loop);
}

static gboolean on_close_request(GtkWindow *window, gpointer data) {
    (void)window;
    close_app(data);
    return FALSE;
}

static gboolean same_origin(App *app, const char *uri);

/* Fills `key` with random hex digits, or ends the program. */
static void make_key(char key[KEY_LENGTH + 1]) {
    unsigned char bytes[KEY_LENGTH / 2];
    if (getrandom(bytes, sizeof bytes, 0) != (ssize_t)sizeof bytes) {
        perror("d6-window: getrandom");
        exit(1);
    }
    for (size_t i = 0; i < sizeof bytes; i++) snprintf(key + 2 * i, 3, "%02x", bytes[i]);
}

static void on_script_message(WebKitUserContentManager *manager, JSCValue *message, gpointer data) {
    (void)manager;
    App *app = data;
    if (!jsc_value_is_string(message)) return;
    char *text = jsc_value_to_string(message);
    const char *page = webkit_web_view_get_uri(app->view);
    /* The key shows that the bridge sent this and not a frame, and the address that the app's own
     * page is the one open. JSON.stringify never writes a raw newline, so this stays one line. */
    if (page != NULL && same_origin(app, page) && strncmp(text, app->key, KEY_LENGTH) == 0) {
        write_line(text + KEY_LENGTH);
    }
    g_free(text);
}

static void on_load_changed(WebKitWebView *view, WebKitLoadEvent event, gpointer data) {
    (void)data;
    if (event != WEBKIT_LOAD_FINISHED) return;
    write_event("loaded", "url", webkit_web_view_get_uri(view));
}

/* The page's process died: crashed, ran out of memory, or never started
 * (WebKit's bubblewrap sandbox can't run in some containers). Say so and
 * close, rather than leave a blank window that never answers. */
static void on_web_process_terminated(WebKitWebView *view, WebKitWebProcessTerminationReason reason,
                                      gpointer data) {
    (void)view;
    const char *why = reason == WEBKIT_WEB_PROCESS_CRASHED          ? "crashed"
                      : reason == WEBKIT_WEB_PROCESS_EXCEEDED_MEMORY_LIMIT ? "ran out of memory"
                                                                    : "was stopped";
    g_printerr("d6-window: the page's web process %s\n", why);
    close_app(data);
}

static gboolean same_origin(App *app, const char *uri) {
    /* A page loaded as text without a base has no origin, and its address is about:blank. */
    if (g_str_has_prefix(uri, "about:")) return app->origin == NULL;
    char *origin = origin_of(uri);
    gboolean same = origin != NULL && app->origin != NULL && strcmp(origin, app->origin) == 0;
    g_free(origin);
    return same;
}

/* Clicking a link to another site, or one that opens a new window, opens it
 * in the system browser: the window stays on the app's own pages. Other
 * loads (redirects, iframes) go ahead; pages elsewhere get no calls through
 * either way (see on_script_message). */
static gboolean on_decide_policy(WebKitWebView *view, WebKitPolicyDecision *decision,
                                 WebKitPolicyDecisionType type, gpointer data) {
    (void)view;
    App *app = data;
    if (type != WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION &&
        type != WEBKIT_POLICY_DECISION_TYPE_NEW_WINDOW_ACTION) {
        return FALSE;
    }
    WebKitNavigationAction *action =
        webkit_navigation_policy_decision_get_navigation_action(WEBKIT_NAVIGATION_POLICY_DECISION(decision));
    const char *uri = webkit_uri_request_get_uri(webkit_navigation_action_get_request(action));
    if (type == WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION) {
        gboolean clicked = webkit_navigation_action_get_navigation_type(action) == WEBKIT_NAVIGATION_TYPE_LINK_CLICKED;
        if (!clicked || same_origin(app, uri)) return FALSE;
    }
    webkit_policy_decision_ignore(decision);
    if (!g_str_has_prefix(uri, "about:")) {
        GtkUriLauncher *launcher = gtk_uri_launcher_new(uri);
        gtk_uri_launcher_launch(launcher, app->window, NULL, NULL, NULL);
        g_object_unref(launcher);
    }
    return TRUE;
}

static int int_field(GHashTable *fields, const char *name, int fallback) {
    const char *text = g_hash_table_lookup(fields, name);
    if (text == NULL) return fallback;
    char *end = NULL;
    long number = strtol(text, &end, 10);
    return end == text || number <= 0 || number > 100000 ? fallback : (int)number;
}

static void run_op(App *app, const char *line) {
    GHashTable *fields = read_flat_object(line);
    if (fields == NULL) {
        g_printerr("d6-window: not a flat JSON object: %s\n", line);
        return;
    }
    const char *op = g_hash_table_lookup(fields, "op");
    if (g_strcmp0(op, "title") == 0) {
        const char *title = g_hash_table_lookup(fields, "title");
        gtk_window_set_title(app->window, title == NULL ? "" : title);
    } else if (g_strcmp0(op, "size") == 0) {
        gtk_window_set_default_size(app->window, int_field(fields, "width", 800), int_field(fields, "height", 600));
    } else if (g_strcmp0(op, "url") == 0) {
        const char *url = g_hash_table_lookup(fields, "url");
        if (url != NULL) {
            set_origin(app, url);
            webkit_web_view_load_uri(app->view, url);
        }
    } else if (g_strcmp0(op, "html") == 0) {
        const char *html = g_hash_table_lookup(fields, "html");
        const char *base = g_hash_table_lookup(fields, "base");
        set_origin(app, base);
        webkit_web_view_load_html(app->view, html == NULL ? "" : html, base);
    } else if (g_strcmp0(op, "eval") == 0) {
        const char *js = g_hash_table_lookup(fields, "js");
        if (js != NULL) webkit_web_view_evaluate_javascript(app->view, js, -1, NULL, NULL, NULL, NULL, NULL);
    } else if (g_strcmp0(op, "devtools") == 0) {
        webkit_settings_set_enable_developer_extras(webkit_web_view_get_settings(app->view), TRUE);
    } else if (g_strcmp0(op, "show") == 0) {
        gtk_window_present(app->window);
    } else if (g_strcmp0(op, "close") == 0) {
        close_app(app);
    } else {
        g_printerr("d6-window: unknown op: %s\n", op == NULL ? "(none)" : op);
    }
    g_hash_table_unref(fields);
}

static void read_next(App *app);

static void on_line(GObject *source, GAsyncResult *result, gpointer data) {
    App *app = data;
    GError *error = NULL;
    gsize length = 0;
    char *line = g_data_input_stream_read_line_finish_utf8(G_DATA_INPUT_STREAM(source), result, &length, &error);
    if (line == NULL) {
        /* End of input or a read error: the d6 program is gone. */
        if (error != NULL) {
            g_printerr("d6-window: %s\n", error->message);
            g_error_free(error);
        }
        close_app(app);
        return;
    }
    if (length > 0) run_op(app, line);
    g_free(line);
    if (!app->closed) read_next(app);
}

static void read_next(App *app) {
    g_data_input_stream_read_line_async(app->input, G_PRIORITY_DEFAULT, NULL, on_line, app);
}

int main(int argc, char **argv) {
    if (argc > 1 && (strcmp(argv[1], "--version") == 0 || strcmp(argv[1], "-v") == 0)) {
        printf("d6-window (WebKitGTK %u.%u.%u)\n", webkit_get_major_version(), webkit_get_minor_version(),
               webkit_get_micro_version());
        return 0;
    }
    if (argc > 1) {
        fprintf(stderr, "usage: d6-window\nStarted by the d6 window cut; reads JSON lines on stdin.\n");
        return 2;
    }

    gtk_init();
    App app = {0};
    app.loop = g_main_loop_new(NULL, FALSE);

    app.window = GTK_WINDOW(gtk_window_new());
    gtk_window_set_default_size(app.window, 800, 600);
    g_signal_connect(app.window, "close-request", G_CALLBACK(on_close_request), &app);

    app.view = WEBKIT_WEB_VIEW(webkit_web_view_new());
    WebKitUserContentManager *content = webkit_web_view_get_user_content_manager(app.view);
    make_key(app.key);
    char *script = g_strconcat(BRIDGE_SCRIPT, "('", app.key, "');\n", NULL);
    WebKitUserScript *bridge =
        webkit_user_script_new(script, WEBKIT_USER_CONTENT_INJECT_TOP_FRAME,
                               WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_START, NULL, NULL);
    webkit_user_content_manager_add_script(content, bridge);
    webkit_user_script_unref(bridge);
    g_free(script);
    webkit_user_content_manager_register_script_message_handler(content, "d6", NULL);
    g_signal_connect(content, "script-message-received::d6", G_CALLBACK(on_script_message), &app);
    g_signal_connect(app.view, "load-changed", G_CALLBACK(on_load_changed), &app);
    g_signal_connect(app.view, "decide-policy", G_CALLBACK(on_decide_policy), &app);
    g_signal_connect(app.view, "web-process-terminated", G_CALLBACK(on_web_process_terminated), &app);
    gtk_window_set_child(app.window, GTK_WIDGET(app.view));

    GInputStream *stdin_stream = g_unix_input_stream_new(0, FALSE);
    app.input = g_data_input_stream_new(stdin_stream);
    g_object_unref(stdin_stream);
    read_next(&app);

    g_main_loop_run(app.loop);

    if (!app.closed) close_app(&app);
    gtk_window_destroy(app.window);
    g_object_unref(app.input);
    g_main_loop_unref(app.loop);
    g_free(app.origin);
    return 0;
}
