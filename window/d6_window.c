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
 * Only the app's own origin gets the bridge: following a link elsewhere opens
 * it in the system browser instead. End of input (the d6 program exited)
 * closes the window.
 */

#include <gio/gunixinputstream.h>
#include <gtk/gtk.h>
#include <jsc/jsc.h>
#include <stdio.h>
#include <string.h>
#include <webkit/webkit.h>

static const char *BRIDGE_SCRIPT =
    "(() => {\n"
    "  if (window.d6) return;\n"
    "  let next = 1;\n"
    "  const pending = new Map();\n"
    "  const listeners = new Map();\n"
    "  const post = (message) =>\n"
    "    window.webkit.messageHandlers.d6.postMessage(JSON.stringify(message));\n"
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
    "})();\n";

typedef struct {
    GMainLoop *loop;
    GtkWindow *window;
    WebKitWebView *view;
    GDataInputStream *input;
    JSCContext *json;
    /* scheme://host:port of the app's own pages; NULL until a page loads. */
    char *origin;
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

/* Writes {"event": name} plus one optional string field. */
static void write_event(App *app, const char *name, const char *key, const char *value) {
    JSCValue *event = jsc_value_new_object(app->json, NULL, NULL);
    JSCValue *name_value = jsc_value_new_string(app->json, name);
    jsc_value_object_set_property(event, "event", name_value);
    g_object_unref(name_value);
    if (key != NULL) {
        JSCValue *field = jsc_value_new_string(app->json, value == NULL ? "" : value);
        jsc_value_object_set_property(event, key, field);
        g_object_unref(field);
    }
    char *json = jsc_value_to_json(event, 0);
    write_line(json);
    g_free(json);
    g_object_unref(event);
}

static void close_app(App *app) {
    if (app->closed) return;
    app->closed = TRUE;
    write_event(app, "closed", NULL, NULL);
    g_main_loop_quit(app->loop);
}

static gboolean on_close_request(GtkWindow *window, gpointer data) {
    (void)window;
    close_app(data);
    return FALSE;
}

static gboolean same_origin(App *app, const char *uri);

static void on_script_message(WebKitUserContentManager *manager, JSCValue *message, gpointer data) {
    (void)manager;
    App *app = data;
    if (!jsc_value_is_string(message)) return;
    /* The bridge is only in the top frame, so the view's page is the sender.
     * A page from anywhere else gets no calls through. */
    const char *page = webkit_web_view_get_uri(app->view);
    if (page == NULL || !same_origin(app, page)) return;
    char *json = jsc_value_to_string(message);
    /* JSON.stringify never writes a raw newline, so this stays one line. */
    write_line(json);
    g_free(json);
}

static void on_load_changed(WebKitWebView *view, WebKitLoadEvent event, gpointer data) {
    App *app = data;
    if (event != WEBKIT_LOAD_FINISHED) return;
    write_event(app, "loaded", "url", webkit_web_view_get_uri(view));
}

static gboolean same_origin(App *app, const char *uri) {
    if (g_str_has_prefix(uri, "about:") || g_str_has_prefix(uri, "data:")) return TRUE;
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

/* A string property of object, or NULL; the caller frees it. */
static char *string_field(JSCValue *object, const char *name) {
    JSCValue *value = jsc_value_object_get_property(object, name);
    char *text = jsc_value_is_string(value) ? jsc_value_to_string(value) : NULL;
    g_object_unref(value);
    return text;
}

static int int_field(JSCValue *object, const char *name, int fallback) {
    JSCValue *value = jsc_value_object_get_property(object, name);
    int number = jsc_value_is_number(value) ? jsc_value_to_int32(value) : fallback;
    g_object_unref(value);
    return number;
}

static void run_op(App *app, const char *line) {
    JSCValue *message = jsc_value_new_from_json(app->json, line);
    if (message == NULL || !jsc_value_is_object(message)) {
        g_printerr("d6-window: not a JSON object: %s\n", line);
        if (message != NULL) g_object_unref(message);
        return;
    }
    char *op = string_field(message, "op");
    if (g_strcmp0(op, "title") == 0) {
        char *title = string_field(message, "title");
        gtk_window_set_title(app->window, title == NULL ? "" : title);
        g_free(title);
    } else if (g_strcmp0(op, "size") == 0) {
        gtk_window_set_default_size(app->window, int_field(message, "width", 800),
                                    int_field(message, "height", 600));
    } else if (g_strcmp0(op, "url") == 0) {
        char *url = string_field(message, "url");
        if (url != NULL) {
            set_origin(app, url);
            webkit_web_view_load_uri(app->view, url);
        }
        g_free(url);
    } else if (g_strcmp0(op, "html") == 0) {
        char *html = string_field(message, "html");
        char *base = string_field(message, "base");
        set_origin(app, base);
        webkit_web_view_load_html(app->view, html == NULL ? "" : html, base);
        g_free(html);
        g_free(base);
    } else if (g_strcmp0(op, "eval") == 0) {
        char *js = string_field(message, "js");
        if (js != NULL) webkit_web_view_evaluate_javascript(app->view, js, -1, NULL, NULL, NULL, NULL, NULL);
        g_free(js);
    } else if (g_strcmp0(op, "devtools") == 0) {
        webkit_settings_set_enable_developer_extras(webkit_web_view_get_settings(app->view), TRUE);
    } else if (g_strcmp0(op, "show") == 0) {
        gtk_window_present(app->window);
    } else if (g_strcmp0(op, "close") == 0) {
        close_app(app);
    } else {
        g_printerr("d6-window: unknown op: %s\n", op == NULL ? "(none)" : op);
    }
    g_free(op);
    g_object_unref(message);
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
    app.json = jsc_context_new();

    app.window = GTK_WINDOW(gtk_window_new());
    gtk_window_set_default_size(app.window, 800, 600);
    g_signal_connect(app.window, "close-request", G_CALLBACK(on_close_request), &app);

    app.view = WEBKIT_WEB_VIEW(webkit_web_view_new());
    WebKitUserContentManager *content = webkit_web_view_get_user_content_manager(app.view);
    WebKitUserScript *bridge =
        webkit_user_script_new(BRIDGE_SCRIPT, WEBKIT_USER_CONTENT_INJECT_TOP_FRAME,
                               WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_START, NULL, NULL);
    webkit_user_content_manager_add_script(content, bridge);
    webkit_user_script_unref(bridge);
    webkit_user_content_manager_register_script_message_handler(content, "d6", NULL);
    g_signal_connect(content, "script-message-received::d6", G_CALLBACK(on_script_message), &app);
    g_signal_connect(app.view, "load-changed", G_CALLBACK(on_load_changed), &app);
    g_signal_connect(app.view, "decide-policy", G_CALLBACK(on_decide_policy), &app);
    gtk_window_set_child(app.window, GTK_WIDGET(app.view));

    GInputStream *stdin_stream = g_unix_input_stream_new(0, FALSE);
    app.input = g_data_input_stream_new(stdin_stream);
    g_object_unref(stdin_stream);
    read_next(&app);

    g_main_loop_run(app.loop);

    if (!app.closed) close_app(&app);
    gtk_window_destroy(app.window);
    g_object_unref(app.input);
    g_object_unref(app.json);
    g_main_loop_unref(app.loop);
    g_free(app.origin);
    return 0;
}
