// zen-web.c — visor WebKitGTK fullscreen para entorno Zen
// Compilar: gcc zen-web.c -o zen-web `pkg-config --cflags --libs webkit2gtk-4.0 gtk+-3.0`
// Instalar: sudo mv zen-web /usr/local/bin/zen-web
// Recursos: /usr/local/share/zen-shell/{index.html, apps.html, adblock.js, style.css}

#include <webkit2/webkit2.h>
#include <gtk/gtk.h>
#include <string.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>
#include <glib/gstdio.h>

static gchar *zen_home_uri = NULL;
static char *program_path = NULL;

static gboolean on_key_press(GtkWidget *widget, GdkEventKey *event, gpointer user_data) {
    if (event->keyval == GDK_KEY_Escape) {
        gtk_main_quit();
        return TRUE;
    }
    return FALSE;
}

static gboolean is_local_path(const char *input) {
    struct stat st;
    return stat(input, &st) == 0;
}

static gboolean is_directory_path(const char *input) {
    struct stat st;
    return (stat(input, &st) == 0) && S_ISDIR(st.st_mode);
}

static gboolean is_image_file(const char *path) {
    return g_str_has_suffix(path, ".png") || g_str_has_suffix(path, ".jpg") || g_str_has_suffix(path, ".jpeg");
}

static gboolean is_media_file(const char *path) {
    return g_str_has_suffix(path, ".mp4") || g_str_has_suffix(path, ".webm") ||
           g_str_has_suffix(path, ".mp3") || g_str_has_suffix(path, ".ogg");
}

static gchar *resolve_uri(const char *input) {
    if (is_local_path(input)) {
        char *resolved = realpath(input, NULL);
        if (resolved) {
            gchar *uri = g_strdup_printf("file://%s", resolved);
            free(resolved);
            return uri;
        }
    }
    if (g_str_has_prefix(input, "http://") || g_str_has_prefix(input, "https://")) {
        return g_strdup(input);
    }
    return g_strdup_printf("https://%s", input);
}

static void open_image_viewer(const char *path) {
    GtkWidget *window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(window), "Imagen");
    GtkWidget *image = gtk_image_new_from_file(path);
    gtk_container_add(GTK_CONTAINER(window), image);
    gtk_widget_show_all(window);
}

static void open_media_viewer(const char *path, WebKitWebView *web_view) {
    gchar *html = g_strdup_printf(
        "<!DOCTYPE html><html><body style='background:#2a2a2a;text-align:center;'>"
        "<video controls autoplay style='max-width:90%%;margin-top:40px;'>"
        "<source src='file://%s'>"
        "Tu navegador no soporta video/audio HTML5."
        "</video></body></html>", path);
    webkit_web_view_load_html(web_view, html, NULL);
    g_free(html);
}

int main(int argc, char *argv[]) {
    gtk_init(&argc, &argv);
    program_path = argv[0];

    // WebKit data manager con rutas bajo ~/.local/share/web-zen y ~/.cache/web-zen
    WebKitWebsiteDataManager *data_manager = webkit_website_data_manager_new(
        "base-data-directory", g_build_filename(g_get_home_dir(), ".local", "share", "web-zen", NULL),
        "base-cache-directory", g_build_filename(g_get_home_dir(), ".cache", "web-zen", NULL),
        NULL);
    WebKitWebContext *context = webkit_web_context_new_with_website_data_manager(data_manager);

    // Manager de contenido y adblock desde /usr/local/share/zen-shell/adblock.js
    WebKitUserContentManager *content_manager = webkit_user_content_manager_new();
    gchar *adblock_script = NULL;
    g_file_get_contents("/usr/local/share/zen-shell/adblock.js", &adblock_script, NULL, NULL);
    if (adblock_script) {
        WebKitUserScript *script = webkit_user_script_new(
            adblock_script,
            WEBKIT_USER_CONTENT_INJECT_ALL_FRAMES,
            WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_START,
            NULL, NULL);
        webkit_user_content_manager_add_script(content_manager, script);
        g_free(adblock_script);
    }

    WebKitWebView *web_view = WEBKIT_WEB_VIEW(
        webkit_web_view_new_with_user_content_manager(content_manager));

    WebKitSettings *settings = webkit_web_view_get_settings(web_view);
    webkit_settings_set_enable_javascript(settings, TRUE);
    webkit_settings_set_enable_webgl(settings, TRUE);
    webkit_settings_set_enable_webaudio(settings, TRUE);
    webkit_settings_set_enable_media_stream(settings, TRUE);
    webkit_settings_set_enable_write_console_messages_to_stdout(settings, TRUE);
    webkit_settings_set_enable_developer_extras(settings, TRUE);
    webkit_settings_set_enable_page_cache(settings, TRUE);
    webkit_settings_set_enable_site_specific_quirks(settings, TRUE);

    GtkWidget *window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(window), "Zen-Web");
    gtk_window_set_decorated(GTK_WINDOW(window), FALSE);
    gtk_window_fullscreen(GTK_WINDOW(window));

    gtk_container_add(GTK_CONTAINER(window), GTK_WIDGET(web_view));

    g_signal_connect(window, "key-press-event", G_CALLBACK(on_key_press), NULL);
    g_signal_connect(window, "destroy", G_CALLBACK(gtk_main_quit), NULL);

    // Determina objetivo inicial según argumento
    if (argc > 1) {
        const char *arg = argv[1];
        if (is_image_file(arg)) {
            open_image_viewer(arg);
            zen_home_uri = resolve_uri("/usr/local/share/zen-shell/index.html");
        } else if (is_media_file(arg)) {
            open_media_viewer(arg, web_view);
            zen_home_uri = NULL;
        } else if (is_directory_path(arg)) {
            zen_home_uri = resolve_uri(arg);
        } else if (is_local_path(arg) || g_str_has_prefix(arg, "http://") || g_str_has_prefix(arg, "https://")) {
            zen_home_uri = resolve_uri(arg);
        } else {
            const gchar *engine = "https://www.google.com/search?q=%s";
            zen_home_uri = g_strdup_printf(engine, arg);
        }
    } else {
        zen_home_uri = resolve_uri("/usr/local/share/zen-shell/index.html");
    }

    if (zen_home_uri) {
        webkit_web_view_load_uri(web_view, zen_home_uri);
    }

    gtk_widget_show_all(window);
    gtk_main();

    g_free(zen_home_uri);
    return 0;
}
