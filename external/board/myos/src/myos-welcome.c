#include <ctype.h>
#include <errno.h>
#include <gtk/gtk.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <unistd.h>

#define BACKGROUNDS_DIR "/usr/share/backgrounds"
#define PREVIEW_W 230
#define PREVIEW_H 144

typedef struct {
    unsigned long long prev_total;
    unsigned long long prev_idle;
    gboolean has_prev_cpu;
    guint fast_timer_id;
    guint stats_timer_id;
    guint audio_debounce_id;

    GtkWidget *window;
    GtkWidget *notebook;
    GtkWidget *autostart_check;

    /* System Info tab */
    GtkWidget *cpu_label;
    GtkWidget *cpu_bar;
    GtkWidget *ram_label;
    GtkWidget *ram_bar;
    GtkWidget *uptime_label;

    /* Display tab */
    char *display_output;
    GtkWidget *display_output_label;
    GtkWidget *display_current_label;
    GtkWidget *display_combo;
    GtkWidget *display_apply_btn;
    GtkWidget *display_status_label;

    /* Appearance tab */
    char *selected_wallpaper;
    GtkWidget *wp_list;
    GtkWidget *wp_preview;
    GtkWidget *wp_name_label;
    GtkWidget *wp_apply_btn;
    GtkWidget *wp_status_label;

    /* Audio & Power tab */
    gboolean updating_audio;
    gboolean audio_available;
    GtkWidget *audio_value_label;
    GtkWidget *audio_scale;
    GtkWidget *audio_mute_btn;
    GtkWidget *audio_status_label;

    /* Wi-Fi tab */
    char *wifi_iface;
    char *selected_ssid;
    gboolean selected_ssid_open;
    guint wifi_scan_timer_id;
    GtkWidget *wifi_iface_label;
    GtkWidget *wifi_conn_label;
    GtkWidget *wifi_list;
    GtkWidget *wifi_scan_btn;
    GtkWidget *wifi_connect_btn;
    GtkWidget *wifi_disconnect_btn;
    GtkWidget *wifi_status_label;
} AppState;

static char *get_autostart_marker_path(void) {
    const char *home = g_get_home_dir();
    return g_build_filename(home, ".config", "myos-welcome", "no-autostart", NULL);
}

static void strip_quotes_and_newline(char *s) {
    size_t len = strlen(s);
    while (len > 0 && (s[len - 1] == '\n' || s[len - 1] == '\r' || s[len - 1] == ' ' || s[len - 1] == '\t')) {
        s[--len] = '\0';
    }
    if (len >= 2 && ((s[0] == '"' && s[len - 1] == '"') || (s[0] == '\'' && s[len - 1] == '\''))) {
        memmove(s, s + 1, len - 2);
        s[len - 2] = '\0';
    }
}

static void trim_trailing(char *s) {
    if (!s) return;
    size_t len = strlen(s);
    while (len > 0 && (s[len - 1] == '\n' || s[len - 1] == '\r' || s[len - 1] == ' ' || s[len - 1] == '\t')) {
        s[--len] = '\0';
    }
}

static gboolean run_cmd_sync(const char *const *argv, char **stdout_out, char **stderr_out,
                             int *exit_code_out, char **err_msg_out) {
    char *std_out = NULL;
    char *std_err = NULL;
    int wait_status = 0;
    GError *err = NULL;

    if (stdout_out) *stdout_out = NULL;
    if (stderr_out) *stderr_out = NULL;
    if (exit_code_out) *exit_code_out = -1;
    if (err_msg_out) *err_msg_out = NULL;

    if (!g_spawn_sync(NULL, (char **)argv, NULL, G_SPAWN_SEARCH_PATH,
                      NULL, NULL, &std_out, &std_err, &wait_status, &err)) {
        if (err_msg_out) {
            *err_msg_out = g_strdup(err ? err->message : "Failed to execute command");
        }
        g_clear_error(&err);
        g_free(std_out);
        g_free(std_err);
        return FALSE;
    }

    int code = -1;
    gboolean ok = FALSE;
    if (WIFEXITED(wait_status)) {
        code = WEXITSTATUS(wait_status);
        ok = (code == 0);
    } else if (WIFSIGNALED(wait_status)) {
        code = 128 + WTERMSIG(wait_status);
    }

    if (exit_code_out) *exit_code_out = code;
    if (stdout_out) {
        *stdout_out = std_out;
    } else {
        g_free(std_out);
    }
    if (stderr_out) {
        *stderr_out = std_err;
    } else {
        if (!ok && err_msg_out && std_err && *std_err) {
            trim_trailing(std_err);
            *err_msg_out = g_strdup(std_err);
        }
        g_free(std_err);
    }

    if (!ok && err_msg_out && !*err_msg_out) {
        if (stderr_out && *stderr_out && **stderr_out) {
            char *msg = g_strdup(*stderr_out);
            trim_trailing(msg);
            *err_msg_out = msg;
        } else {
            *err_msg_out = g_strdup_printf("Command exited with status %d", code);
        }
    }

    return ok;
}

static void show_error_dialog(GtkWidget *parent, const char *title, const char *message) {
    GtkWidget *toplevel = parent ? gtk_widget_get_toplevel(parent) : NULL;
    GtkWindow *win = (toplevel && GTK_IS_WINDOW(toplevel)) ? GTK_WINDOW(toplevel) : NULL;
    GtkWidget *dlg = gtk_message_dialog_new(
        win, GTK_DIALOG_DESTROY_WITH_PARENT, GTK_MESSAGE_ERROR, GTK_BUTTONS_CLOSE,
        "%s", title);
    if (message && *message) {
        gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dlg), "%s", message);
    }
    gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);
}

static GtkWidget *make_section_heading(const char *text) {
    GtkWidget *lbl = gtk_label_new(text);
    gtk_widget_set_halign(lbl, GTK_ALIGN_START);
    gtk_style_context_add_class(gtk_widget_get_style_context(lbl), "section-title");
    return lbl;
}

static GtkWidget *make_key_label(const char *text) {
    GtkWidget *lbl = gtk_label_new(text);
    gtk_widget_set_halign(lbl, GTK_ALIGN_START);
    gtk_style_context_add_class(gtk_widget_get_style_context(lbl), "info-key");
    return lbl;
}

static GtkWidget *make_val_label(const char *text) {
    GtkWidget *lbl = gtk_label_new(text);
    gtk_widget_set_halign(lbl, GTK_ALIGN_START);
    gtk_style_context_add_class(gtk_widget_get_style_context(lbl), "info-val");
    return lbl;
}

static void set_status_label(GtkWidget *lbl, const char *text, gboolean is_error) {
    if (!lbl) return;
    gtk_label_set_text(GTK_LABEL(lbl), text ? text : "");
    GtkStyleContext *ctx = gtk_widget_get_style_context(lbl);
    gtk_style_context_remove_class(ctx, "status-ok");
    gtk_style_context_remove_class(ctx, "status-err");
    if (text && *text) {
        gtk_style_context_add_class(ctx, is_error ? "status-err" : "status-ok");
    }
}

/* ---------- System Info Helpers ---------- */

static void read_os_release(char *name_out, size_t name_sz, char *pretty_out, size_t pretty_sz) {
    g_strlcpy(name_out, "MYOS", name_sz);
    g_strlcpy(pretty_out, "MYOS", pretty_sz);

    FILE *fp = fopen("/etc/os-release", "r");
    if (!fp) {
        fp = fopen("/usr/lib/os-release", "r");
    }
    if (!fp) {
        return;
    }

    char line[256];
    gboolean got_pretty = FALSE;
    gboolean got_name = FALSE;

    while (fgets(line, sizeof(line), fp)) {
        if (g_str_has_prefix(line, "PRETTY_NAME=")) {
            char *val = line + strlen("PRETTY_NAME=");
            strip_quotes_and_newline(val);
            if (*val) {
                g_strlcpy(pretty_out, val, pretty_sz);
                got_pretty = TRUE;
            }
        } else if (g_str_has_prefix(line, "NAME=")) {
            char *val = line + strlen("NAME=");
            strip_quotes_and_newline(val);
            if (*val) {
                g_strlcpy(name_out, val, name_sz);
                got_name = TRUE;
            }
        }
    }

    fclose(fp);

    if (!got_pretty && got_name) {
        g_strlcpy(pretty_out, name_out, pretty_sz);
    }
}

static gboolean read_cpu_times(unsigned long long *total_out, unsigned long long *idle_out) {
    FILE *fp = fopen("/proc/stat", "r");
    if (!fp) return FALSE;

    char line[256];
    gboolean ok = FALSE;
    if (fgets(line, sizeof(line), fp) && g_str_has_prefix(line, "cpu ")) {
        unsigned long long user = 0, nice = 0, system = 0, idle = 0;
        unsigned long long iowait = 0, irq = 0, softirq = 0, steal = 0;
        int n = sscanf(line + 4, "%llu %llu %llu %llu %llu %llu %llu %llu",
                       &user, &nice, &system, &idle, &iowait, &irq, &softirq, &steal);
        if (n >= 4) {
            *idle_out = idle + iowait;
            *total_out = user + nice + system + idle + iowait + irq + softirq + steal;
            ok = TRUE;
        }
    }

    fclose(fp);
    return ok;
}

static gboolean read_meminfo(unsigned long long *total_kb, unsigned long long *used_kb) {
    FILE *fp = fopen("/proc/meminfo", "r");
    if (!fp) return FALSE;

    char line[256];
    unsigned long long mem_total = 0;
    unsigned long long mem_avail = 0;
    unsigned long long mem_free = 0;
    unsigned long long buffers = 0;
    unsigned long long cached = 0;
    gboolean has_avail = FALSE;

    while (fgets(line, sizeof(line), fp)) {
        unsigned long long val = 0;
        if (sscanf(line, "MemTotal: %llu kB", &val) == 1) {
            mem_total = val;
        } else if (sscanf(line, "MemAvailable: %llu kB", &val) == 1) {
            mem_avail = val;
            has_avail = TRUE;
        } else if (sscanf(line, "MemFree: %llu kB", &val) == 1) {
            mem_free = val;
        } else if (sscanf(line, "Buffers: %llu kB", &val) == 1) {
            buffers = val;
        } else if (sscanf(line, "Cached: %llu kB", &val) == 1) {
            cached = val;
        }
    }

    fclose(fp);

    if (mem_total == 0) return FALSE;

    if (!has_avail) {
        unsigned long long reclaimable = mem_free + buffers + cached;
        mem_avail = (reclaimable <= mem_total) ? reclaimable : mem_total;
    }

    *total_kb = mem_total;
    *used_kb = (mem_avail <= mem_total) ? (mem_total - mem_avail) : 0;
    return TRUE;
}

static gboolean read_uptime(double *uptime_sec) {
    FILE *fp = fopen("/proc/uptime", "r");
    if (!fp) return FALSE;

    double up = 0.0;
    gboolean ok = (fscanf(fp, "%lf", &up) == 1);
    fclose(fp);

    if (ok) *uptime_sec = up;
    return ok;
}

static void format_uptime(double sec, char *buf, size_t sz) {
    long total = (long)sec;
    long days = total / 86400;
    long hours = (total % 86400) / 3600;
    long mins = (total % 3600) / 60;
    long secs = total % 60;

    if (days > 0) {
        snprintf(buf, sz, "%ldd %ldh %ldm %lds", days, hours, mins, secs);
    } else if (hours > 0) {
        snprintf(buf, sz, "%ldh %ldm %lds", hours, mins, secs);
    } else {
        snprintf(buf, sz, "%ldm %lds", mins, secs);
    }
}

static gboolean update_stats(gpointer user_data) {
    AppState *st = (AppState *)user_data;

    unsigned long long total = 0, idle = 0;
    if (read_cpu_times(&total, &idle)) {
        if (st->has_prev_cpu && total > st->prev_total) {
            unsigned long long d_total = total - st->prev_total;
            unsigned long long d_idle = (idle >= st->prev_idle) ? (idle - st->prev_idle) : 0;
            double usage = 100.0 * (double)(d_total - d_idle) / (double)d_total;
            if (usage < 0.0) usage = 0.0;
            if (usage > 100.0) usage = 100.0;

            char buf[64];
            snprintf(buf, sizeof(buf), "%.1f%%", usage);
            gtk_label_set_text(GTK_LABEL(st->cpu_label), buf);
            gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(st->cpu_bar), usage / 100.0);
        }
        st->prev_total = total;
        st->prev_idle = idle;
        st->has_prev_cpu = TRUE;
    } else {
        gtk_label_set_text(GTK_LABEL(st->cpu_label), "N/A");
    }

    unsigned long long mem_total_kb = 0, mem_used_kb = 0;
    if (read_meminfo(&mem_total_kb, &mem_used_kb) && mem_total_kb > 0) {
        double used_mib = (double)mem_used_kb / 1024.0;
        double total_mib = (double)mem_total_kb / 1024.0;
        double pct = 100.0 * (double)mem_used_kb / (double)mem_total_kb;
        if (pct < 0.0) pct = 0.0;
        if (pct > 100.0) pct = 100.0;

        char buf[96];
        snprintf(buf, sizeof(buf), "%.0f / %.0f MiB (%.1f%%)", used_mib, total_mib, pct);
        gtk_label_set_text(GTK_LABEL(st->ram_label), buf);
        gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(st->ram_bar), pct / 100.0);
    } else {
        gtk_label_set_text(GTK_LABEL(st->ram_label), "N/A");
    }

    double up_sec = 0.0;
    if (read_uptime(&up_sec)) {
        char buf[64];
        format_uptime(up_sec, buf, sizeof(buf));
        gtk_label_set_text(GTK_LABEL(st->uptime_label), buf);
    } else {
        gtk_label_set_text(GTK_LABEL(st->uptime_label), "N/A");
    }

    return G_SOURCE_CONTINUE;
}

static gboolean initial_cpu_tick(gpointer user_data) {
    AppState *st = (AppState *)user_data;
    st->fast_timer_id = 0;
    update_stats(st);
    return G_SOURCE_REMOVE;
}

static void launch_app(GtkWidget *widget, gpointer cmd_ptr) {
    const char *cmd = (const char *)cmd_ptr;
    GError *err = NULL;
    if (!g_spawn_command_line_async(cmd, &err)) {
        show_error_dialog(widget, "Launch Failed",
                          err ? err->message : "Unable to start application");
        g_clear_error(&err);
    }
}

/* ---------- Display Tab (xrandr) ---------- */

static gboolean is_valid_mode_token(const char *tok) {
    const char *x = strchr(tok, 'x');
    if (!x || x == tok || *(x + 1) == '\0') return FALSE;
    for (const char *p = tok; p < x; p++) {
        if (!g_ascii_isdigit(*p)) return FALSE;
    }
    for (const char *p = x + 1; *p; p++) {
        if (!g_ascii_isdigit(*p)) return FALSE;
    }
    return TRUE;
}

static gboolean mode_already_added(GPtrArray *modes, const char *mode) {
    for (guint i = 0; i < modes->len; i++) {
        if (strcmp((const char *)g_ptr_array_index(modes, i), mode) == 0) {
            return TRUE;
        }
    }
    return FALSE;
}

static void refresh_display_info(AppState *st) {
    gtk_combo_box_text_remove_all(GTK_COMBO_BOX_TEXT(st->display_combo));
    g_free(st->display_output);
    st->display_output = NULL;

    const char *argv[] = {"xrandr", "--query", NULL};
    char *out = NULL;
    char *err_msg = NULL;

    if (!run_cmd_sync(argv, &out, NULL, NULL, &err_msg)) {
        gtk_label_set_text(GTK_LABEL(st->display_output_label), "Unavailable");
        gtk_label_set_text(GTK_LABEL(st->display_current_label), "Unknown");
        gtk_widget_set_sensitive(st->display_combo, FALSE);
        gtk_widget_set_sensitive(st->display_apply_btn, FALSE);
        set_status_label(st->display_status_label,
                         err_msg ? err_msg : "xrandr failed to query displays.", TRUE);
        g_free(out);
        g_free(err_msg);
        return;
    }

    GPtrArray *modes = g_ptr_array_new_with_free_func(g_free);
    char *active_mode = NULL;
    gboolean in_connected = FALSE;

    char **lines = g_strsplit(out ? out : "", "\n", -1);
    for (int i = 0; lines[i] != NULL; i++) {
        const char *line = lines[i];
        if (!*line) continue;

        if (!g_ascii_isspace(line[0])) {
            if (in_connected && modes->len > 0) {
                break;
            }
            in_connected = FALSE;
            char **parts = g_strsplit_set(line, " \t", -1);
            if (parts[0] && parts[1] && strcmp(parts[1], "connected") == 0) {
                g_free(st->display_output);
                st->display_output = g_strdup(parts[0]);
                in_connected = TRUE;
            }
            g_strfreev(parts);
        } else if (in_connected) {
            const char *p = line;
            while (*p && g_ascii_isspace(*p)) p++;
            const char *end = p;
            while (*end && !g_ascii_isspace(*end)) end++;
            if (end > p) {
                char *tok = g_strndup(p, (gsize)(end - p));
                if (is_valid_mode_token(tok)) {
                    if (!mode_already_added(modes, tok)) {
                        g_ptr_array_add(modes, g_strdup(tok));
                    }
                    if (strchr(line, '*') != NULL && !active_mode) {
                        active_mode = g_strdup(tok);
                    }
                }
                g_free(tok);
            }
        }
    }
    g_strfreev(lines);
    g_free(out);
    g_free(err_msg);

    if (!st->display_output) {
        gtk_label_set_text(GTK_LABEL(st->display_output_label), "None detected");
        gtk_label_set_text(GTK_LABEL(st->display_current_label), "N/A");
        gtk_widget_set_sensitive(st->display_combo, FALSE);
        gtk_widget_set_sensitive(st->display_apply_btn, FALSE);
        set_status_label(st->display_status_label, "No connected display output found.", TRUE);
        g_free(active_mode);
        g_ptr_array_free(modes, TRUE);
        return;
    }

    gtk_label_set_text(GTK_LABEL(st->display_output_label), st->display_output);
    gtk_label_set_text(GTK_LABEL(st->display_current_label), active_mode ? active_mode : "Unknown");

    if (modes->len == 0) {
        gtk_widget_set_sensitive(st->display_combo, FALSE);
        gtk_widget_set_sensitive(st->display_apply_btn, FALSE);
        set_status_label(st->display_status_label, "No selectable resolutions reported.", TRUE);
    } else {
        int active_idx = 0;
        for (guint i = 0; i < modes->len; i++) {
            const char *m = (const char *)g_ptr_array_index(modes, i);
            gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(st->display_combo), m);
            if (active_mode && strcmp(m, active_mode) == 0) {
                active_idx = (int)i;
            }
        }
        gtk_combo_box_set_active(GTK_COMBO_BOX(st->display_combo), active_idx);
        gtk_widget_set_sensitive(st->display_combo, TRUE);
        gtk_widget_set_sensitive(st->display_apply_btn, TRUE);
        if (modes->len == 1) {
            set_status_label(st->display_status_label, "Only one resolution is available.", FALSE);
        } else {
            set_status_label(st->display_status_label, "", FALSE);
        }
    }

    g_free(active_mode);
    g_ptr_array_free(modes, TRUE);
}

static void on_display_refresh(GtkButton *btn, gpointer user_data) {
    (void)btn;
    refresh_display_info((AppState *)user_data);
}

static void on_display_apply(GtkButton *btn, gpointer user_data) {
    (void)btn;
    AppState *st = (AppState *)user_data;

    if (!st->display_output) {
        set_status_label(st->display_status_label, "No connected display output.", TRUE);
        return;
    }

    char *mode = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(st->display_combo));
    if (!mode || !*mode) {
        g_free(mode);
        set_status_label(st->display_status_label, "Select a resolution first.", TRUE);
        return;
    }

    const char *argv[] = {"xrandr", "--output", st->display_output, "--mode", mode, NULL};
    char *err_msg = NULL;
    if (run_cmd_sync(argv, NULL, NULL, NULL, &err_msg)) {
        char msg[160];
        snprintf(msg, sizeof(msg), "Applied %s on %s.", mode, st->display_output);
        gtk_label_set_text(GTK_LABEL(st->display_current_label), mode);
        set_status_label(st->display_status_label, msg, FALSE);
    } else {
        set_status_label(st->display_status_label,
                         err_msg ? err_msg : "Failed to apply resolution.", TRUE);
    }

    g_free(err_msg);
    g_free(mode);
}

/* ---------- Appearance Tab (feh) ---------- */

static gboolean is_image_filename(const char *name) {
    char *lower = g_ascii_strdown(name, -1);
    gboolean match = g_str_has_suffix(lower, ".png") ||
                     g_str_has_suffix(lower, ".jpg") ||
                     g_str_has_suffix(lower, ".jpeg") ||
                     g_str_has_suffix(lower, ".bmp") ||
                     g_str_has_suffix(lower, ".webp");
    g_free(lower);
    return match;
}

static void update_wallpaper_preview(AppState *st, const char *filename) {
    g_free(st->selected_wallpaper);
    st->selected_wallpaper = NULL;

    if (!filename || !*filename) {
        gtk_image_clear(GTK_IMAGE(st->wp_preview));
        gtk_label_set_text(GTK_LABEL(st->wp_name_label), "No wallpaper selected");
        gtk_widget_set_sensitive(st->wp_apply_btn, FALSE);
        return;
    }

    char *full_path = g_build_filename(BACKGROUNDS_DIR, filename, NULL);
    st->selected_wallpaper = full_path;
    gtk_label_set_text(GTK_LABEL(st->wp_name_label), filename);
    gtk_widget_set_sensitive(st->wp_apply_btn, TRUE);

    GError *err = NULL;
    GdkPixbuf *pix = gdk_pixbuf_new_from_file_at_scale(full_path, PREVIEW_W, PREVIEW_H, TRUE, &err);
    if (pix) {
        gtk_image_set_from_pixbuf(GTK_IMAGE(st->wp_preview), pix);
        g_object_unref(pix);
        set_status_label(st->wp_status_label, "", FALSE);
    } else {
        gtk_image_clear(GTK_IMAGE(st->wp_preview));
        set_status_label(st->wp_status_label,
                         err ? err->message : "Unable to preview image.", TRUE);
        g_clear_error(&err);
    }
}

static void on_wp_row_selected(GtkListBox *box, GtkListBoxRow *row, gpointer user_data) {
    (void)box;
    AppState *st = (AppState *)user_data;
    if (!row) {
        update_wallpaper_preview(st, NULL);
        return;
    }
    const char *filename = (const char *)g_object_get_data(G_OBJECT(row), "filename");
    update_wallpaper_preview(st, filename);
}

static gint compare_strings(gconstpointer a, gconstpointer b) {
    return g_strcmp0(*(const char *const *)a, *(const char *const *)b);
}

static void refresh_wallpapers(AppState *st) {
    GList *children = gtk_container_get_children(GTK_CONTAINER(st->wp_list));
    for (GList *l = children; l != NULL; l = l->next) {
        gtk_widget_destroy(GTK_WIDGET(l->data));
    }
    g_list_free(children);

    GError *err = NULL;
    GDir *dir = g_dir_open(BACKGROUNDS_DIR, 0, &err);
    if (!dir) {
        update_wallpaper_preview(st, NULL);
        set_status_label(st->wp_status_label,
                         err ? err->message : "Backgrounds directory not found.", TRUE);
        g_clear_error(&err);
        return;
    }

    GPtrArray *files = g_ptr_array_new_with_free_func(g_free);
    const char *entry;
    while ((entry = g_dir_read_name(dir)) != NULL) {
        if (!is_image_filename(entry)) continue;
        char *path = g_build_filename(BACKGROUNDS_DIR, entry, NULL);
        if (g_file_test(path, G_FILE_TEST_IS_REGULAR)) {
            g_ptr_array_add(files, g_strdup(entry));
        }
        g_free(path);
    }
    g_dir_close(dir);

    g_ptr_array_sort(files, compare_strings);

    if (files->len == 0) {
        update_wallpaper_preview(st, NULL);
        set_status_label(st->wp_status_label,
                         "No images found in /usr/share/backgrounds/.", TRUE);
        g_ptr_array_free(files, TRUE);
        return;
    }

    GtkListBoxRow *select_row = NULL;
    for (guint i = 0; i < files->len; i++) {
        const char *name = (const char *)g_ptr_array_index(files, i);
        GtkWidget *row = gtk_list_box_row_new();
        GtkWidget *lbl = gtk_label_new(name);
        gtk_widget_set_halign(lbl, GTK_ALIGN_START);
        gtk_widget_set_margin_start(lbl, 8);
        gtk_widget_set_margin_end(lbl, 8);
        gtk_widget_set_margin_top(lbl, 6);
        gtk_widget_set_margin_bottom(lbl, 6);
        gtk_container_add(GTK_CONTAINER(row), lbl);
        g_object_set_data_full(G_OBJECT(row), "filename", g_strdup(name), g_free);
        gtk_list_box_insert(GTK_LIST_BOX(st->wp_list), row, -1);

        if (!select_row && strcmp(name, "default.png") == 0) {
            select_row = GTK_LIST_BOX_ROW(row);
        }
    }

    gtk_widget_show_all(st->wp_list);
    if (!select_row) {
        select_row = gtk_list_box_get_row_at_index(GTK_LIST_BOX(st->wp_list), 0);
    }
    if (select_row) {
        gtk_list_box_select_row(GTK_LIST_BOX(st->wp_list), select_row);
    }

    g_ptr_array_free(files, TRUE);
}

static void on_wp_refresh(GtkButton *btn, gpointer user_data) {
    (void)btn;
    refresh_wallpapers((AppState *)user_data);
}

static void on_wp_apply(GtkButton *btn, gpointer user_data) {
    (void)btn;
    AppState *st = (AppState *)user_data;

    if (!st->selected_wallpaper) {
        set_status_label(st->wp_status_label, "Select a wallpaper first.", TRUE);
        return;
    }

    const char *argv[] = {"feh", "--bg-scale", st->selected_wallpaper, NULL};
    char *err_msg = NULL;
    if (run_cmd_sync(argv, NULL, NULL, NULL, &err_msg)) {
        char *base = g_path_get_basename(st->selected_wallpaper);
        char msg[192];
        snprintf(msg, sizeof(msg), "Applied wallpaper: %s", base);
        set_status_label(st->wp_status_label, msg, FALSE);
        g_free(base);
    } else {
        set_status_label(st->wp_status_label,
                         err_msg ? err_msg : "Failed to apply wallpaper with feh.", TRUE);
    }
    g_free(err_msg);
}

/* ---------- Audio & Power Tab (amixer, reboot, poweroff) ---------- */

static void update_audio_label(AppState *st, int vol, gboolean muted) {
    if (!st->audio_available) {
        gtk_label_set_text(GTK_LABEL(st->audio_value_label), "Unavailable");
        return;
    }
    char buf[64];
    if (muted) {
        snprintf(buf, sizeof(buf), "%d%% (Muted)", vol);
    } else {
        snprintf(buf, sizeof(buf), "%d%%", vol);
    }
    gtk_label_set_text(GTK_LABEL(st->audio_value_label), buf);
    gtk_button_set_label(GTK_BUTTON(st->audio_mute_btn), muted ? "Unmute" : "Mute");
}

static void refresh_audio_info(AppState *st) {
    const char *argv[] = {"amixer", "sget", "Master", NULL};
    char *out = NULL;
    char *err_msg = NULL;

    if (!run_cmd_sync(argv, &out, NULL, NULL, &err_msg)) {
        st->audio_available = FALSE;
        gtk_widget_set_sensitive(st->audio_scale, FALSE);
        gtk_widget_set_sensitive(st->audio_mute_btn, FALSE);
        update_audio_label(st, 0, FALSE);
        set_status_label(st->audio_status_label,
                         err_msg ? err_msg : "ALSA Master control unavailable.", TRUE);
        g_free(out);
        g_free(err_msg);
        return;
    }

    int vol = -1;
    gboolean muted = FALSE;
    gboolean got_mute = FALSE;

    char **lines = g_strsplit(out ? out : "", "\n", -1);
    for (int i = 0; lines[i] != NULL; i++) {
        const char *line = lines[i];
        const char *p = line;
        while ((p = strchr(p, '[')) != NULL) {
            int parsed = 0;
            if (vol < 0 && sscanf(p, "[%d%%]", &parsed) == 1) {
                if (parsed < 0) parsed = 0;
                if (parsed > 100) parsed = 100;
                vol = parsed;
            } else if (!got_mute && g_str_has_prefix(p, "[off]")) {
                muted = TRUE;
                got_mute = TRUE;
            } else if (!got_mute && g_str_has_prefix(p, "[on]")) {
                muted = FALSE;
                got_mute = TRUE;
            }
            p++;
        }
        if (vol >= 0 && got_mute) {
            break;
        }
    }
    g_strfreev(lines);
    g_free(out);
    g_free(err_msg);

    if (vol < 0) {
        st->audio_available = FALSE;
        gtk_widget_set_sensitive(st->audio_scale, FALSE);
        gtk_widget_set_sensitive(st->audio_mute_btn, FALSE);
        update_audio_label(st, 0, FALSE);
        set_status_label(st->audio_status_label, "Could not parse Master volume.", TRUE);
        return;
    }

    st->audio_available = TRUE;
    gtk_widget_set_sensitive(st->audio_scale, TRUE);
    gtk_widget_set_sensitive(st->audio_mute_btn, TRUE);

    st->updating_audio = TRUE;
    gtk_range_set_value(GTK_RANGE(st->audio_scale), (double)vol);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(st->audio_mute_btn), muted);
    update_audio_label(st, vol, muted);
    st->updating_audio = FALSE;

    set_status_label(st->audio_status_label, "", FALSE);
}

static gboolean apply_volume_debounced(gpointer user_data) {
    AppState *st = (AppState *)user_data;
    st->audio_debounce_id = 0;

    if (!st->audio_available) return G_SOURCE_REMOVE;

    int vol = (int)(gtk_range_get_value(GTK_RANGE(st->audio_scale)) + 0.5);
    if (vol < 0) vol = 0;
    if (vol > 100) vol = 100;

    char vol_arg[16];
    snprintf(vol_arg, sizeof(vol_arg), "%d%%", vol);
    const char *argv[] = {"amixer", "sset", "Master", vol_arg, NULL};
    char *err_msg = NULL;

    if (run_cmd_sync(argv, NULL, NULL, NULL, &err_msg)) {
        gboolean muted = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(st->audio_mute_btn));
        update_audio_label(st, vol, muted);
        set_status_label(st->audio_status_label, "", FALSE);
    } else {
        set_status_label(st->audio_status_label,
                         err_msg ? err_msg : "Failed to set volume.", TRUE);
    }
    g_free(err_msg);
    return G_SOURCE_REMOVE;
}

static void on_audio_value_changed(GtkRange *range, gpointer user_data) {
    AppState *st = (AppState *)user_data;
    if (st->updating_audio || !st->audio_available) return;

    int vol = (int)(gtk_range_get_value(range) + 0.5);
    gboolean muted = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(st->audio_mute_btn));
    update_audio_label(st, vol, muted);

    if (st->audio_debounce_id != 0) {
        g_source_remove(st->audio_debounce_id);
    }
    st->audio_debounce_id = g_timeout_add(80, apply_volume_debounced, st);
}

static void on_audio_mute_toggled(GtkToggleButton *btn, gpointer user_data) {
    AppState *st = (AppState *)user_data;
    if (st->updating_audio || !st->audio_available) return;

    gboolean mute = gtk_toggle_button_get_active(btn);
    const char *argv[] = {"amixer", "sset", "Master", mute ? "mute" : "unmute", NULL};
    char *err_msg = NULL;

    if (run_cmd_sync(argv, NULL, NULL, NULL, &err_msg)) {
        int vol = (int)(gtk_range_get_value(GTK_RANGE(st->audio_scale)) + 0.5);
        update_audio_label(st, vol, mute);
        set_status_label(st->audio_status_label, mute ? "Audio muted." : "Audio unmuted.", FALSE);
    } else {
        st->updating_audio = TRUE;
        gtk_toggle_button_set_active(btn, !mute);
        st->updating_audio = FALSE;
        set_status_label(st->audio_status_label,
                         err_msg ? err_msg : "Failed to toggle mute.", TRUE);
    }
    g_free(err_msg);
}

static void on_audio_refresh(GtkButton *btn, gpointer user_data) {
    (void)btn;
    refresh_audio_info((AppState *)user_data);
}

static void confirm_power_action(GtkWidget *btn, AppState *st, const char *verb,
                                 const char *action, const char *prompt) {
    GtkWidget *toplevel = gtk_widget_get_toplevel(btn);
    GtkWindow *win = (toplevel && GTK_IS_WINDOW(toplevel)) ? GTK_WINDOW(toplevel) : NULL;
    GtkWidget *dlg = gtk_message_dialog_new(
        win, GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
        GTK_MESSAGE_QUESTION, GTK_BUTTONS_NONE, "%s", prompt);
    gtk_dialog_add_button(GTK_DIALOG(dlg), "Cancel", GTK_RESPONSE_CANCEL);
    gtk_dialog_add_button(GTK_DIALOG(dlg), verb, GTK_RESPONSE_ACCEPT);
    gtk_dialog_set_default_response(GTK_DIALOG(dlg), GTK_RESPONSE_CANCEL);

    int resp = gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);

    if (resp != GTK_RESPONSE_ACCEPT) return;

    char *argv[] = {"sudo", (char *)action, NULL};
    GError *err = NULL;
    if (!g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, &err)) {
        set_status_label(st->audio_status_label,
                         err ? err->message : "Failed to execute power command.", TRUE);
        show_error_dialog(st->window, "Power Action Failed",
                          err ? err->message : "Unable to run power command.");
        g_clear_error(&err);
    }
}

static void on_reboot_clicked(GtkButton *btn, gpointer user_data) {
    confirm_power_action(GTK_WIDGET(btn), (AppState *)user_data,
                         "Reboot", "reboot", "Reboot the system now?");
}

static void on_poweroff_clicked(GtkButton *btn, gpointer user_data) {
    confirm_power_action(GTK_WIDGET(btn), (AppState *)user_data,
                         "Poweroff", "poweroff", "Power off the system now?");
}

/* ---------- Wi-Fi Tab (iw, wpa_cli) ---------- */

static void clear_wifi_list(AppState *st) {
    GList *children = gtk_container_get_children(GTK_CONTAINER(st->wifi_list));
    for (GList *l = children; l != NULL; l = l->next) {
        gtk_widget_destroy(GTK_WIDGET(l->data));
    }
    g_list_free(children);
    g_free(st->selected_ssid);
    st->selected_ssid = NULL;
    st->selected_ssid_open = FALSE;
    gtk_widget_set_sensitive(st->wifi_connect_btn, FALSE);
}

static char *detect_wifi_interface(void) {
    const char *argv[] = {"iw", "dev", NULL};
    char *out = NULL;
    char *err_msg = NULL;
    if (!run_cmd_sync(argv, &out, NULL, NULL, &err_msg)) {
        g_free(out);
        g_free(err_msg);
        return NULL;
    }

    char *iface = NULL;
    char **lines = g_strsplit(out ? out : "", "\n", -1);
    for (int i = 0; lines[i] != NULL; i++) {
        const char *p = lines[i];
        while (*p && g_ascii_isspace(*p)) p++;
        if (g_str_has_prefix(p, "Interface ")) {
            char *name = g_strdup(p + strlen("Interface "));
            trim_trailing(name);
            if (*name) {
                iface = name;
                break;
            }
            g_free(name);
        }
    }
    g_strfreev(lines);
    g_free(out);
    g_free(err_msg);
    return iface;
}

static gboolean ensure_wpa_supplicant_running(AppState *st) {
    if (!st->wifi_iface) return FALSE;

    const char *ping_argv[] = {"wpa_cli", "-i", st->wifi_iface, "ping", NULL};
    char *out = NULL;
    gboolean alive = run_cmd_sync(ping_argv, &out, NULL, NULL, NULL);
    gboolean pong = (alive && out && strstr(out, "PONG") != NULL);
    g_free(out);
    if (pong) return TRUE;

    const char *start_argv[] = {
        "wpa_supplicant", "-B", "-i", st->wifi_iface,
        "-c", "/etc/wpa_supplicant.conf", NULL
    };
    char *err_msg = NULL;
    gboolean started = run_cmd_sync(start_argv, NULL, NULL, NULL, &err_msg);
    if (!started) {
        set_status_label(st->wifi_status_label,
                         err_msg ? err_msg : "Failed to start wpa_supplicant.", TRUE);
    }
    g_free(err_msg);
    return started;
}

static void refresh_wifi_status(AppState *st) {
    g_free(st->wifi_iface);
    st->wifi_iface = detect_wifi_interface();

    if (!st->wifi_iface) {
        clear_wifi_list(st);
        gtk_label_set_text(GTK_LABEL(st->wifi_iface_label), "None");
        gtk_label_set_text(GTK_LABEL(st->wifi_conn_label), "No wireless adapter detected");
        gtk_widget_set_sensitive(st->wifi_scan_btn, FALSE);
        gtk_widget_set_sensitive(st->wifi_connect_btn, FALSE);
        gtk_widget_set_sensitive(st->wifi_disconnect_btn, FALSE);
        set_status_label(st->wifi_status_label,
                         "No wireless adapter detected.", FALSE);
        return;
    }

    gtk_label_set_text(GTK_LABEL(st->wifi_iface_label), st->wifi_iface);
    gtk_widget_set_sensitive(st->wifi_scan_btn, TRUE);
    gtk_widget_set_sensitive(st->wifi_disconnect_btn, TRUE);

    const char *argv[] = {"wpa_cli", "-i", st->wifi_iface, "status", NULL};
    char *out = NULL;
    if (!run_cmd_sync(argv, &out, NULL, NULL, NULL) || !out) {
        gtk_label_set_text(GTK_LABEL(st->wifi_conn_label), "Not connected (supplicant idle)");
        set_status_label(st->wifi_status_label,
                         "Click Scan to search for nearby Wi-Fi networks.", FALSE);
        g_free(out);
        return;
    }

    char *state = NULL;
    char *ssid = NULL;
    char *ip = NULL;
    char **lines = g_strsplit(out, "\n", -1);
    for (int i = 0; lines[i] != NULL; i++) {
        if (g_str_has_prefix(lines[i], "wpa_state=")) {
            g_free(state);
            state = g_strdup(lines[i] + strlen("wpa_state="));
            trim_trailing(state);
        } else if (g_str_has_prefix(lines[i], "ssid=")) {
            g_free(ssid);
            ssid = g_strdup(lines[i] + strlen("ssid="));
            trim_trailing(ssid);
        } else if (g_str_has_prefix(lines[i], "ip_address=")) {
            g_free(ip);
            ip = g_strdup(lines[i] + strlen("ip_address="));
            trim_trailing(ip);
        }
    }
    g_strfreev(lines);
    g_free(out);

    if (state && strcmp(state, "COMPLETED") == 0 && ssid && *ssid) {
        char buf[256];
        if (ip && *ip) {
            snprintf(buf, sizeof(buf), "Connected to %s (%s)", ssid, ip);
        } else {
            snprintf(buf, sizeof(buf), "Connected to %s", ssid);
        }
        gtk_label_set_text(GTK_LABEL(st->wifi_conn_label), buf);
    } else if (state && *state) {
        gtk_label_set_text(GTK_LABEL(st->wifi_conn_label), state);
    } else {
        gtk_label_set_text(GTK_LABEL(st->wifi_conn_label), "Disconnected");
    }

    set_status_label(st->wifi_status_label, "", FALSE);
    g_free(state);
    g_free(ssid);
    g_free(ip);
}

typedef struct {
    char *ssid;
    int signal;
    gboolean is_open;
    char *security;
} WifiNet;

static void wifi_net_free(gpointer data) {
    WifiNet *n = (WifiNet *)data;
    g_free(n->ssid);
    g_free(n->security);
    g_free(n);
}

static gint compare_wifi_nets(gconstpointer a, gconstpointer b) {
    const WifiNet *na = *(const WifiNet *const *)a;
    const WifiNet *nb = *(const WifiNet *const *)b;
    return (nb->signal - na->signal);
}

static void on_wifi_row_selected(GtkListBox *box, GtkListBoxRow *row, gpointer user_data) {
    (void)box;
    AppState *st = (AppState *)user_data;
    g_free(st->selected_ssid);
    st->selected_ssid = NULL;
    st->selected_ssid_open = FALSE;

    if (!row) {
        gtk_widget_set_sensitive(st->wifi_connect_btn, FALSE);
        return;
    }

    const char *ssid = (const char *)g_object_get_data(G_OBJECT(row), "ssid");
    gboolean is_open = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(row), "is_open"));
    if (ssid && *ssid) {
        st->selected_ssid = g_strdup(ssid);
        st->selected_ssid_open = is_open;
        gtk_widget_set_sensitive(st->wifi_connect_btn, TRUE);
    } else {
        gtk_widget_set_sensitive(st->wifi_connect_btn, FALSE);
    }
}

static gboolean finish_wifi_scan(gpointer user_data) {
    AppState *st = (AppState *)user_data;
    st->wifi_scan_timer_id = 0;

    if (!st->wifi_iface) {
        gtk_widget_set_sensitive(st->wifi_scan_btn, FALSE);
        return G_SOURCE_REMOVE;
    }

    gtk_widget_set_sensitive(st->wifi_scan_btn, TRUE);

    const char *argv[] = {"wpa_cli", "-i", st->wifi_iface, "scan_results", NULL};
    char *out = NULL;
    char *err_msg = NULL;
    if (!run_cmd_sync(argv, &out, NULL, NULL, &err_msg)) {
        set_status_label(st->wifi_status_label,
                         err_msg ? err_msg : "Failed to read scan results.", TRUE);
        g_free(out);
        g_free(err_msg);
        return G_SOURCE_REMOVE;
    }

    clear_wifi_list(st);
    GPtrArray *nets = g_ptr_array_new_with_free_func(wifi_net_free);

    char **lines = g_strsplit(out ? out : "", "\n", -1);
    for (int i = 0; lines[i] != NULL; i++) {
        if (i == 0 && strstr(lines[i], "bssid")) continue;
        char **cols = g_strsplit(lines[i], "\t", 5);
        int ncols = g_strv_length(cols);
        if (ncols >= 5) {
            char *ssid = g_strdup(cols[4]);
            trim_trailing(ssid);
            if (*ssid) {
                int sig = atoi(cols[2]);
                const char *flags = cols[3];
                gboolean is_open = (strstr(flags, "WPA") == NULL &&
                                    strstr(flags, "RSN") == NULL &&
                                    strstr(flags, "WEP") == NULL);
                const char *sec = is_open ? "Open" :
                                  (strstr(flags, "SAE") ? "WPA3" :
                                   (strstr(flags, "WPA2") || strstr(flags, "RSN")) ? "WPA2" :
                                   strstr(flags, "WPA") ? "WPA" : "WEP");

                gboolean updated = FALSE;
                for (guint j = 0; j < nets->len; j++) {
                    WifiNet *existing = (WifiNet *)g_ptr_array_index(nets, j);
                    if (strcmp(existing->ssid, ssid) == 0) {
                        if (sig > existing->signal) {
                            existing->signal = sig;
                            existing->is_open = is_open;
                            g_free(existing->security);
                            existing->security = g_strdup(sec);
                        }
                        updated = TRUE;
                        break;
                    }
                }
                if (!updated) {
                    WifiNet *n = g_new0(WifiNet, 1);
                    n->ssid = g_strdup(ssid);
                    n->signal = sig;
                    n->is_open = is_open;
                    n->security = g_strdup(sec);
                    g_ptr_array_add(nets, n);
                }
            }
            g_free(ssid);
        }
        g_strfreev(cols);
    }
    g_strfreev(lines);
    g_free(out);
    g_free(err_msg);

    g_ptr_array_sort(nets, compare_wifi_nets);

    if (nets->len == 0) {
        set_status_label(st->wifi_status_label, "No networks found.", FALSE);
        g_ptr_array_free(nets, TRUE);
        return G_SOURCE_REMOVE;
    }

    for (guint i = 0; i < nets->len; i++) {
        WifiNet *n = (WifiNet *)g_ptr_array_index(nets, i);
        GtkWidget *row = gtk_list_box_row_new();
        GtkWidget *hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
        gtk_widget_set_margin_start(hbox, 8);
        gtk_widget_set_margin_end(hbox, 8);
        gtk_widget_set_margin_top(hbox, 5);
        gtk_widget_set_margin_bottom(hbox, 5);

        GtkWidget *ssid_lbl = gtk_label_new(n->ssid);
        gtk_widget_set_halign(ssid_lbl, GTK_ALIGN_START);
        gtk_box_pack_start(GTK_BOX(hbox), ssid_lbl, TRUE, TRUE, 0);

        char meta[64];
        snprintf(meta, sizeof(meta), "%s  (%d dBm)", n->security, n->signal);
        GtkWidget *meta_lbl = gtk_label_new(meta);
        gtk_style_context_add_class(gtk_widget_get_style_context(meta_lbl), "info-key");
        gtk_box_pack_end(GTK_BOX(hbox), meta_lbl, FALSE, FALSE, 0);

        gtk_container_add(GTK_CONTAINER(row), hbox);
        g_object_set_data_full(G_OBJECT(row), "ssid", g_strdup(n->ssid), g_free);
        g_object_set_data(G_OBJECT(row), "is_open", GINT_TO_POINTER(n->is_open));
        gtk_list_box_insert(GTK_LIST_BOX(st->wifi_list), row, -1);
    }

    gtk_widget_show_all(st->wifi_list);
    char msg[64];
    snprintf(msg, sizeof(msg), "Found %u network%s.", nets->len, nets->len == 1 ? "" : "s");
    set_status_label(st->wifi_status_label, msg, FALSE);
    g_ptr_array_free(nets, TRUE);
    return G_SOURCE_REMOVE;
}

static void on_wifi_scan_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    AppState *st = (AppState *)user_data;

    if (!st->wifi_iface) {
        refresh_wifi_status(st);
        if (!st->wifi_iface) return;
    }

    if (!ensure_wpa_supplicant_running(st)) {
        return;
    }

    const char *argv[] = {"wpa_cli", "-i", st->wifi_iface, "scan", NULL};
    char *out = NULL;
    char *err_msg = NULL;
    if (!run_cmd_sync(argv, &out, NULL, NULL, &err_msg)) {
        set_status_label(st->wifi_status_label,
                         err_msg ? err_msg : "Wi-Fi scan failed.", TRUE);
        g_free(out);
        g_free(err_msg);
        return;
    }
    g_free(out);
    g_free(err_msg);

    gtk_widget_set_sensitive(st->wifi_scan_btn, FALSE);
    set_status_label(st->wifi_status_label, "Scanning for networks...", FALSE);

    if (st->wifi_scan_timer_id != 0) {
        g_source_remove(st->wifi_scan_timer_id);
    }
    st->wifi_scan_timer_id = g_timeout_add(1200, finish_wifi_scan, st);
}

static void on_show_pw_toggled(GtkToggleButton *btn, gpointer entry_ptr) {
    gtk_entry_set_visibility(GTK_ENTRY(entry_ptr), gtk_toggle_button_get_active(btn));
}

static void on_wifi_connect_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    AppState *st = (AppState *)user_data;

    if (!st->wifi_iface || !st->selected_ssid) return;
    if (!ensure_wpa_supplicant_running(st)) return;

    char *password = NULL;
    if (!st->selected_ssid_open) {
        GtkWidget *dlg = gtk_dialog_new_with_buttons(
            "Connect to Wi-Fi",
            GTK_WINDOW(st->window),
            GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
            "Cancel", GTK_RESPONSE_CANCEL,
            "Connect", GTK_RESPONSE_ACCEPT,
            NULL);
        gtk_dialog_set_default_response(GTK_DIALOG(dlg), GTK_RESPONSE_ACCEPT);

        GtkWidget *content = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
        gtk_container_set_border_width(GTK_CONTAINER(content), 14);
        gtk_box_set_spacing(GTK_BOX(content), 8);

        char prompt[256];
        snprintf(prompt, sizeof(prompt), "Enter password for \"%s\":", st->selected_ssid);
        GtkWidget *lbl = gtk_label_new(prompt);
        gtk_widget_set_halign(lbl, GTK_ALIGN_START);
        gtk_box_pack_start(GTK_BOX(content), lbl, FALSE, FALSE, 0);

        GtkWidget *entry = gtk_entry_new();
        gtk_entry_set_visibility(GTK_ENTRY(entry), FALSE);
        gtk_entry_set_activates_default(GTK_ENTRY(entry), TRUE);
        gtk_box_pack_start(GTK_BOX(content), entry, FALSE, FALSE, 0);

        GtkWidget *show_chk = gtk_check_button_new_with_label("Show password");
        g_signal_connect(show_chk, "toggled", G_CALLBACK(on_show_pw_toggled), entry);
        gtk_box_pack_start(GTK_BOX(content), show_chk, FALSE, FALSE, 0);

        gtk_widget_show_all(dlg);
        int resp = gtk_dialog_run(GTK_DIALOG(dlg));
        if (resp == GTK_RESPONSE_ACCEPT) {
            password = g_strdup(gtk_entry_get_text(GTK_ENTRY(entry)));
        }
        gtk_widget_destroy(dlg);

        if (resp != GTK_RESPONSE_ACCEPT) return;
        if (!password || strlen(password) < 8) {
            g_free(password);
            set_status_label(st->wifi_status_label,
                             "WPA password must be at least 8 characters.", TRUE);
            return;
        }
    }

    const char *add_argv[] = {"wpa_cli", "-i", st->wifi_iface, "add_network", NULL};
    char *net_out = NULL;
    char *err_msg = NULL;
    if (!run_cmd_sync(add_argv, &net_out, NULL, NULL, &err_msg) || !net_out) {
        set_status_label(st->wifi_status_label,
                         err_msg ? err_msg : "wpa_cli add_network failed.", TRUE);
        g_free(net_out);
        g_free(err_msg);
        g_free(password);
        return;
    }
    trim_trailing(net_out);
    if (!*net_out || !g_ascii_isdigit(net_out[0])) {
        set_status_label(st->wifi_status_label, "Invalid network ID from wpa_cli.", TRUE);
        g_free(net_out);
        g_free(err_msg);
        g_free(password);
        return;
    }

    char *quoted_ssid = g_strdup_printf("\"%s\"", st->selected_ssid);
    const char *set_ssid_argv[] = {
        "wpa_cli", "-i", st->wifi_iface, "set_network", net_out, "ssid", quoted_ssid, NULL
    };
    gboolean ok = run_cmd_sync(set_ssid_argv, NULL, NULL, NULL, &err_msg);
    g_free(quoted_ssid);

    if (ok) {
        if (st->selected_ssid_open) {
            const char *open_argv[] = {
                "wpa_cli", "-i", st->wifi_iface, "set_network", net_out, "key_mgmt", "NONE", NULL
            };
            ok = run_cmd_sync(open_argv, NULL, NULL, NULL, &err_msg);
        } else {
            char *quoted_psk = g_strdup_printf("\"%s\"", password);
            const char *psk_argv[] = {
                "wpa_cli", "-i", st->wifi_iface, "set_network", net_out, "psk", quoted_psk, NULL
            };
            ok = run_cmd_sync(psk_argv, NULL, NULL, NULL, &err_msg);
            g_free(quoted_psk);
        }
    }

    if (ok) {
        const char *en_argv[] = {"wpa_cli", "-i", st->wifi_iface, "enable_network", net_out, NULL};
        ok = run_cmd_sync(en_argv, NULL, NULL, NULL, &err_msg);
    }
    if (ok) {
        const char *sel_argv[] = {"wpa_cli", "-i", st->wifi_iface, "select_network", net_out, NULL};
        ok = run_cmd_sync(sel_argv, NULL, NULL, NULL, &err_msg);
    }

    if (ok) {
        const char *save_argv[] = {"wpa_cli", "-i", st->wifi_iface, "save_config", NULL};
        run_cmd_sync(save_argv, NULL, NULL, NULL, NULL);
        char msg[256];
        snprintf(msg, sizeof(msg), "Connecting to %s...", st->selected_ssid);
        set_status_label(st->wifi_status_label, msg, FALSE);
        refresh_wifi_status(st);
    } else {
        const char *rm_argv[] = {"wpa_cli", "-i", st->wifi_iface, "remove_network", net_out, NULL};
        run_cmd_sync(rm_argv, NULL, NULL, NULL, NULL);
        set_status_label(st->wifi_status_label,
                         err_msg ? err_msg : "Failed to configure Wi-Fi network.", TRUE);
    }

    g_free(net_out);
    g_free(err_msg);
    g_free(password);
}

static void on_wifi_disconnect_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    AppState *st = (AppState *)user_data;
    if (!st->wifi_iface) return;

    const char *argv[] = {"wpa_cli", "-i", st->wifi_iface, "disconnect", NULL};
    char *err_msg = NULL;
    if (run_cmd_sync(argv, NULL, NULL, NULL, &err_msg)) {
        refresh_wifi_status(st);
        set_status_label(st->wifi_status_label, "Disconnected.", FALSE);
    } else {
        set_status_label(st->wifi_status_label,
                         err_msg ? err_msg : "Failed to disconnect.", TRUE);
    }
    g_free(err_msg);
}

static void on_wifi_refresh_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    refresh_wifi_status((AppState *)user_data);
}

/* ---------- Autostart & Cleanup ---------- */

static void on_autostart_toggled(GtkToggleButton *btn, gpointer user_data) {
    (void)user_data;
    gboolean show_on_startup = gtk_toggle_button_get_active(btn);
    char *marker = get_autostart_marker_path();

    if (show_on_startup) {
        unlink(marker);
    } else {
        char *dir = g_path_get_dirname(marker);
        g_mkdir_with_parents(dir, 0755);
        g_free(dir);
        FILE *fp = fopen(marker, "w");
        if (fp) fclose(fp);
    }

    g_free(marker);
}

static void on_window_destroy(GtkWidget *widget, gpointer user_data) {
    (void)widget;
    AppState *st = (AppState *)user_data;
    if (st->fast_timer_id != 0) {
        g_source_remove(st->fast_timer_id);
        st->fast_timer_id = 0;
    }
    if (st->stats_timer_id != 0) {
        g_source_remove(st->stats_timer_id);
        st->stats_timer_id = 0;
    }
    if (st->audio_debounce_id != 0) {
        g_source_remove(st->audio_debounce_id);
        st->audio_debounce_id = 0;
    }
    if (st->wifi_scan_timer_id != 0) {
        g_source_remove(st->wifi_scan_timer_id);
        st->wifi_scan_timer_id = 0;
    }
    g_free(st->display_output);
    st->display_output = NULL;
    g_free(st->selected_wallpaper);
    st->selected_wallpaper = NULL;
    g_free(st->wifi_iface);
    st->wifi_iface = NULL;
    g_free(st->selected_ssid);
    st->selected_ssid = NULL;
    gtk_main_quit();
}

/* ---------- Styling ---------- */

static void apply_css(void) {
    static const char *css =
        ".welcome-header {"
        "  background-color: #1e293b;"
        "  padding: 14px 20px;"
        "}"
        ".welcome-title {"
        "  color: #f8fafc;"
        "  font-size: 16px;"
        "  font-weight: bold;"
        "}"
        ".welcome-subtitle {"
        "  color: #94a3b8;"
        "  font-size: 11px;"
        "}"
        ".section-title {"
        "  color: #334155;"
        "  font-size: 11px;"
        "  font-weight: bold;"
        "}"
        ".info-key {"
        "  color: #475569;"
        "  font-weight: bold;"
        "}"
        ".info-val {"
        "  color: #0f172a;"
        "}"
        ".launch-btn {"
        "  padding: 7px 10px;"
        "  font-weight: bold;"
        "}"
        ".danger-btn {"
        "  color: #b91c1c;"
        "  font-weight: bold;"
        "}"
        ".status-ok {"
        "  color: #15803d;"
        "  font-size: 11px;"
        "}"
        ".status-err {"
        "  color: #b91c1c;"
        "  font-size: 11px;"
        "}"
        ".preview-frame {"
        "  background-color: #0f172a;"
        "  border: 1px solid #cbd5e1;"
        "  padding: 4px;"
        "}"
        "progressbar trough {"
        "  min-height: 8px;"
        "}"
        "progressbar progress {"
        "  min-height: 8px;"
        "  background-color: #2563eb;"
        "}";

    GtkCssProvider *provider = gtk_css_provider_new();
    gtk_css_provider_load_from_data(provider, css, -1, NULL);
    gtk_style_context_add_provider_for_screen(
        gdk_screen_get_default(),
        GTK_STYLE_PROVIDER(provider),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(provider);
}

/* ---------- Tab Builders ---------- */

static GtkWidget *build_system_tab(AppState *st, const char *os_pretty,
                                   const char *kernel, const char *hostname) {
    GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_container_set_border_width(GTK_CONTAINER(page), 16);

    gtk_box_pack_start(GTK_BOX(page), make_section_heading("SYSTEM INFORMATION"), FALSE, FALSE, 0);

    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 16);
    gtk_box_pack_start(GTK_BOX(page), grid, FALSE, FALSE, 0);

    int row = 0;
    gtk_grid_attach(GTK_GRID(grid), make_key_label("OS"), 0, row, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), make_val_label(os_pretty), 1, row, 1, 1);
    row++;

    gtk_grid_attach(GTK_GRID(grid), make_key_label("Kernel"), 0, row, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), make_val_label(kernel), 1, row, 1, 1);
    row++;

    gtk_grid_attach(GTK_GRID(grid), make_key_label("Hostname"), 0, row, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), make_val_label(hostname), 1, row, 1, 1);
    row++;

    st->uptime_label = make_val_label("...");
    gtk_grid_attach(GTK_GRID(grid), make_key_label("Uptime"), 0, row, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), st->uptime_label, 1, row, 1, 1);
    row++;

    st->cpu_label = make_val_label("Sampling...");
    st->cpu_bar = gtk_progress_bar_new();
    gtk_widget_set_hexpand(st->cpu_bar, TRUE);
    GtkWidget *cpu_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_box_pack_start(GTK_BOX(cpu_box), st->cpu_label, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(cpu_box), st->cpu_bar, FALSE, FALSE, 0);
    gtk_grid_attach(GTK_GRID(grid), make_key_label("CPU Usage"), 0, row, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), cpu_box, 1, row, 1, 1);
    row++;

    st->ram_label = make_val_label("...");
    st->ram_bar = gtk_progress_bar_new();
    gtk_widget_set_hexpand(st->ram_bar, TRUE);
    GtkWidget *ram_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_box_pack_start(GTK_BOX(ram_box), st->ram_label, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ram_box), st->ram_bar, FALSE, FALSE, 0);
    gtk_grid_attach(GTK_GRID(grid), make_key_label("Memory"), 0, row, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), ram_box, 1, row, 1, 1);

    gtk_box_pack_start(GTK_BOX(page), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(page), make_section_heading("QUICK LAUNCH"), FALSE, FALSE, 0);

    GtkWidget *btn_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_box_set_homogeneous(GTK_BOX(btn_box), TRUE);

    GtkWidget *btn_term = gtk_button_new_with_label("Terminal");
    GtkWidget *btn_files = gtk_button_new_with_label("Files");
    GtkWidget *btn_editor = gtk_button_new_with_label("Editor");
    GtkWidget *btn_htop = gtk_button_new_with_label("htop");

    gtk_style_context_add_class(gtk_widget_get_style_context(btn_term), "launch-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(btn_files), "launch-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(btn_editor), "launch-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(btn_htop), "launch-btn");

    g_signal_connect(btn_term, "clicked", G_CALLBACK(launch_app), (gpointer)"xterm");
    g_signal_connect(btn_files, "clicked", G_CALLBACK(launch_app), (gpointer)"pcmanfm");
    g_signal_connect(btn_editor, "clicked", G_CALLBACK(launch_app), (gpointer)"mousepad");
    g_signal_connect(btn_htop, "clicked", G_CALLBACK(launch_app), (gpointer)"xterm -title htop -e htop");

    gtk_box_pack_start(GTK_BOX(btn_box), btn_term, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(btn_box), btn_files, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(btn_box), btn_editor, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(btn_box), btn_htop, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(page), btn_box, FALSE, FALSE, 0);

    return page;
}

static GtkWidget *build_display_tab(AppState *st) {
    GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_container_set_border_width(GTK_CONTAINER(page), 16);

    gtk_box_pack_start(GTK_BOX(page), make_section_heading("DISPLAY SETTINGS"), FALSE, FALSE, 0);

    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 10);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 16);
    gtk_box_pack_start(GTK_BOX(page), grid, FALSE, FALSE, 0);

    st->display_output_label = make_val_label("Detecting...");
    gtk_grid_attach(GTK_GRID(grid), make_key_label("Output"), 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), st->display_output_label, 1, 0, 1, 1);

    st->display_current_label = make_val_label("...");
    gtk_grid_attach(GTK_GRID(grid), make_key_label("Current Mode"), 0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), st->display_current_label, 1, 1, 1, 1);

    st->display_combo = gtk_combo_box_text_new();
    gtk_widget_set_hexpand(st->display_combo, TRUE);
    gtk_grid_attach(GTK_GRID(grid), make_key_label("Resolution"), 0, 2, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), st->display_combo, 1, 2, 1, 1);

    GtkWidget *actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    st->display_apply_btn = gtk_button_new_with_label("Apply Resolution");
    GtkWidget *btn_refresh = gtk_button_new_with_label("Refresh");
    gtk_style_context_add_class(gtk_widget_get_style_context(st->display_apply_btn), "launch-btn");
    g_signal_connect(st->display_apply_btn, "clicked", G_CALLBACK(on_display_apply), st);
    g_signal_connect(btn_refresh, "clicked", G_CALLBACK(on_display_refresh), st);

    gtk_box_pack_start(GTK_BOX(actions), st->display_apply_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(actions), btn_refresh, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(page), actions, FALSE, FALSE, 4);

    st->display_status_label = gtk_label_new("");
    gtk_widget_set_halign(st->display_status_label, GTK_ALIGN_START);
    gtk_label_set_line_wrap(GTK_LABEL(st->display_status_label), TRUE);
    gtk_box_pack_start(GTK_BOX(page), st->display_status_label, FALSE, FALSE, 0);

    return page;
}

static GtkWidget *build_appearance_tab(AppState *st) {
    GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_container_set_border_width(GTK_CONTAINER(page), 16);

    gtk_box_pack_start(GTK_BOX(page), make_section_heading("DESKTOP WALLPAPER"), FALSE, FALSE, 0);

    GtkWidget *split = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 14);
    gtk_box_pack_start(GTK_BOX(page), split, TRUE, TRUE, 0);

    /* Left: scrollable list */
    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
                                   GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(scroll), GTK_SHADOW_IN);
    gtk_widget_set_size_request(scroll, 195, 165);

    st->wp_list = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(st->wp_list), GTK_SELECTION_SINGLE);
    g_signal_connect(st->wp_list, "row-selected", G_CALLBACK(on_wp_row_selected), st);
    gtk_container_add(GTK_CONTAINER(scroll), st->wp_list);
    gtk_box_pack_start(GTK_BOX(split), scroll, TRUE, TRUE, 0);

    /* Right: preview */
    GtkWidget *right = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_box_pack_start(GTK_BOX(split), right, FALSE, FALSE, 0);

    GtkWidget *preview_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(preview_box), "preview-frame");
    gtk_widget_set_size_request(preview_box, PREVIEW_W + 10, PREVIEW_H + 10);

    st->wp_preview = gtk_image_new();
    gtk_widget_set_halign(st->wp_preview, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(st->wp_preview, GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(preview_box), st->wp_preview, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(right), preview_box, FALSE, FALSE, 0);

    st->wp_name_label = make_val_label("No wallpaper selected");
    gtk_widget_set_halign(st->wp_name_label, GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(right), st->wp_name_label, FALSE, FALSE, 0);

    GtkWidget *actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    st->wp_apply_btn = gtk_button_new_with_label("Apply Wallpaper");
    GtkWidget *btn_refresh = gtk_button_new_with_label("Refresh");
    gtk_style_context_add_class(gtk_widget_get_style_context(st->wp_apply_btn), "launch-btn");
    g_signal_connect(st->wp_apply_btn, "clicked", G_CALLBACK(on_wp_apply), st);
    g_signal_connect(btn_refresh, "clicked", G_CALLBACK(on_wp_refresh), st);

    gtk_box_pack_start(GTK_BOX(actions), st->wp_apply_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(actions), btn_refresh, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(page), actions, FALSE, FALSE, 2);

    st->wp_status_label = gtk_label_new("");
    gtk_widget_set_halign(st->wp_status_label, GTK_ALIGN_START);
    gtk_label_set_line_wrap(GTK_LABEL(st->wp_status_label), TRUE);
    gtk_box_pack_start(GTK_BOX(page), st->wp_status_label, FALSE, FALSE, 0);

    return page;
}

static GtkWidget *build_audio_power_tab(AppState *st) {
    GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_container_set_border_width(GTK_CONTAINER(page), 16);

    gtk_box_pack_start(GTK_BOX(page), make_section_heading("AUDIO (ALSA MASTER)"), FALSE, FALSE, 0);

    GtkWidget *vol_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_pack_start(GTK_BOX(vol_row), make_key_label("Master Volume"), FALSE, FALSE, 0);
    st->audio_value_label = make_val_label("...");
    gtk_box_pack_end(GTK_BOX(vol_row), st->audio_value_label, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(page), vol_row, FALSE, FALSE, 0);

    st->audio_scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0.0, 100.0, 1.0);
    gtk_scale_set_draw_value(GTK_SCALE(st->audio_scale), FALSE);
    gtk_widget_set_hexpand(st->audio_scale, TRUE);
    g_signal_connect(st->audio_scale, "value-changed", G_CALLBACK(on_audio_value_changed), st);
    gtk_box_pack_start(GTK_BOX(page), st->audio_scale, FALSE, FALSE, 0);

    GtkWidget *audio_btns = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    st->audio_mute_btn = gtk_toggle_button_new_with_label("Mute");
    gtk_widget_set_size_request(st->audio_mute_btn, 100, -1);
    GtkWidget *btn_refresh = gtk_button_new_with_label("Refresh");
    g_signal_connect(st->audio_mute_btn, "toggled", G_CALLBACK(on_audio_mute_toggled), st);
    g_signal_connect(btn_refresh, "clicked", G_CALLBACK(on_audio_refresh), st);
    gtk_box_pack_start(GTK_BOX(audio_btns), st->audio_mute_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(audio_btns), btn_refresh, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(page), audio_btns, FALSE, FALSE, 0);

    st->audio_status_label = gtk_label_new("");
    gtk_widget_set_halign(st->audio_status_label, GTK_ALIGN_START);
    gtk_label_set_line_wrap(GTK_LABEL(st->audio_status_label), TRUE);
    gtk_box_pack_start(GTK_BOX(page), st->audio_status_label, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(page), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(page), make_section_heading("POWER"), FALSE, FALSE, 0);

    GtkWidget *power_btns = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_set_homogeneous(GTK_BOX(power_btns), TRUE);

    GtkWidget *btn_reboot = gtk_button_new_with_label("Reboot");
    GtkWidget *btn_poweroff = gtk_button_new_with_label("Poweroff");
    gtk_style_context_add_class(gtk_widget_get_style_context(btn_reboot), "launch-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(btn_poweroff), "launch-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(btn_poweroff), "danger-btn");

    g_signal_connect(btn_reboot, "clicked", G_CALLBACK(on_reboot_clicked), st);
    g_signal_connect(btn_poweroff, "clicked", G_CALLBACK(on_poweroff_clicked), st);

    gtk_box_pack_start(GTK_BOX(power_btns), btn_reboot, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(power_btns), btn_poweroff, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(page), power_btns, FALSE, FALSE, 0);

    return page;
}

static GtkWidget *build_wifi_tab(AppState *st) {
    GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_container_set_border_width(GTK_CONTAINER(page), 16);

    gtk_box_pack_start(GTK_BOX(page), make_section_heading("WI-FI NETWORKS"), FALSE, FALSE, 0);

    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 6);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 14);
    gtk_box_pack_start(GTK_BOX(page), grid, FALSE, FALSE, 0);

    st->wifi_iface_label = make_val_label("Detecting...");
    gtk_grid_attach(GTK_GRID(grid), make_key_label("Interface"), 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), st->wifi_iface_label, 1, 0, 1, 1);

    st->wifi_conn_label = make_val_label("...");
    gtk_grid_attach(GTK_GRID(grid), make_key_label("Status"), 0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), st->wifi_conn_label, 1, 1, 1, 1);

    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
                                   GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(scroll), GTK_SHADOW_IN);
    gtk_widget_set_size_request(scroll, -1, 130);

    st->wifi_list = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(st->wifi_list), GTK_SELECTION_SINGLE);
    g_signal_connect(st->wifi_list, "row-selected", G_CALLBACK(on_wifi_row_selected), st);
    gtk_container_add(GTK_CONTAINER(scroll), st->wifi_list);
    gtk_box_pack_start(GTK_BOX(page), scroll, TRUE, TRUE, 0);

    GtkWidget *actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    st->wifi_scan_btn = gtk_button_new_with_label("Scan");
    st->wifi_connect_btn = gtk_button_new_with_label("Connect");
    st->wifi_disconnect_btn = gtk_button_new_with_label("Disconnect");
    GtkWidget *btn_refresh = gtk_button_new_with_label("Refresh");

    gtk_style_context_add_class(gtk_widget_get_style_context(st->wifi_connect_btn), "launch-btn");
    g_signal_connect(st->wifi_scan_btn, "clicked", G_CALLBACK(on_wifi_scan_clicked), st);
    g_signal_connect(st->wifi_connect_btn, "clicked", G_CALLBACK(on_wifi_connect_clicked), st);
    g_signal_connect(st->wifi_disconnect_btn, "clicked", G_CALLBACK(on_wifi_disconnect_clicked), st);
    g_signal_connect(btn_refresh, "clicked", G_CALLBACK(on_wifi_refresh_clicked), st);

    gtk_box_pack_start(GTK_BOX(actions), st->wifi_scan_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(actions), st->wifi_connect_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(actions), st->wifi_disconnect_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(actions), btn_refresh, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(page), actions, FALSE, FALSE, 0);

    st->wifi_status_label = gtk_label_new("");
    gtk_widget_set_halign(st->wifi_status_label, GTK_ALIGN_START);
    gtk_label_set_line_wrap(GTK_LABEL(st->wifi_status_label), TRUE);
    gtk_box_pack_start(GTK_BOX(page), st->wifi_status_label, FALSE, FALSE, 0);

    return page;
}

int main(int argc, char **argv) {
    gboolean autostart_mode = FALSE;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--autostart") == 0) {
            autostart_mode = TRUE;
        }
    }

    char *marker = get_autostart_marker_path();
    gboolean disabled = g_file_test(marker, G_FILE_TEST_EXISTS);
    g_free(marker);

    if (autostart_mode && disabled) {
        return 0;
    }

    gtk_init(&argc, &argv);
    apply_css();

    char os_name[128];
    char os_pretty[192];
    read_os_release(os_name, sizeof(os_name), os_pretty, sizeof(os_pretty));

    struct utsname uts;
    const char *kernel = "Unknown";
    const char *hostname = "Unknown";
    if (uname(&uts) == 0) {
        kernel = uts.release;
        hostname = uts.nodename;
    }

    AppState st;
    memset(&st, 0, sizeof(st));

    char win_title[192];
    snprintf(win_title, sizeof(win_title), "%s - Control Center", os_name);

    st.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(st.window), win_title);
    gtk_window_set_default_size(GTK_WINDOW(st.window), 540, 420);
    gtk_window_set_position(GTK_WINDOW(st.window), GTK_WIN_POS_CENTER);
    gtk_window_set_resizable(GTK_WINDOW(st.window), TRUE);
    g_signal_connect(st.window, "destroy", G_CALLBACK(on_window_destroy), &st);

    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_container_add(GTK_CONTAINER(st.window), root);

    /* Header */
    GtkWidget *header = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_style_context_add_class(gtk_widget_get_style_context(header), "welcome-header");

    char title_buf[192];
    snprintf(title_buf, sizeof(title_buf), "%s Control Center", os_name);
    GtkWidget *title_lbl = gtk_label_new(title_buf);
    gtk_widget_set_halign(title_lbl, GTK_ALIGN_START);
    gtk_style_context_add_class(gtk_widget_get_style_context(title_lbl), "welcome-title");

    GtkWidget *sub_lbl = gtk_label_new(os_pretty);
    gtk_widget_set_halign(sub_lbl, GTK_ALIGN_START);
    gtk_style_context_add_class(gtk_widget_get_style_context(sub_lbl), "welcome-subtitle");

    gtk_box_pack_start(GTK_BOX(header), title_lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(header), sub_lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), header, FALSE, FALSE, 0);

    /* Notebook tabs */
    st.notebook = gtk_notebook_new();
    gtk_widget_set_margin_start(st.notebook, 12);
    gtk_widget_set_margin_end(st.notebook, 12);
    gtk_widget_set_margin_top(st.notebook, 10);
    gtk_widget_set_margin_bottom(st.notebook, 6);

    gtk_notebook_append_page(GTK_NOTEBOOK(st.notebook),
                             build_system_tab(&st, os_pretty, kernel, hostname),
                             gtk_label_new("System Info"));
    gtk_notebook_append_page(GTK_NOTEBOOK(st.notebook),
                             build_display_tab(&st),
                             gtk_label_new("Display"));
    gtk_notebook_append_page(GTK_NOTEBOOK(st.notebook),
                             build_appearance_tab(&st),
                             gtk_label_new("Appearance"));
    gtk_notebook_append_page(GTK_NOTEBOOK(st.notebook),
                             build_audio_power_tab(&st),
                             gtk_label_new("Audio & Power"));
    gtk_notebook_append_page(GTK_NOTEBOOK(st.notebook),
                             build_wifi_tab(&st),
                             gtk_label_new("Wi-Fi"));

    gtk_box_pack_start(GTK_BOX(root), st.notebook, TRUE, TRUE, 0);

    /* Footer */
    GtkWidget *footer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_margin_start(footer, 14);
    gtk_widget_set_margin_end(footer, 14);
    gtk_widget_set_margin_top(footer, 4);
    gtk_widget_set_margin_bottom(footer, 12);

    st.autostart_check = gtk_check_button_new_with_label("Show on startup");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(st.autostart_check), !disabled);
    g_signal_connect(st.autostart_check, "toggled", G_CALLBACK(on_autostart_toggled), NULL);

    GtkWidget *btn_close = gtk_button_new_with_label("Close");
    g_signal_connect(btn_close, "clicked", G_CALLBACK(gtk_main_quit), NULL);

    gtk_box_pack_start(GTK_BOX(footer), st.autostart_check, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(footer), btn_close, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), footer, FALSE, FALSE, 0);

    /* Populate initial state */
    update_stats(&st);
    refresh_display_info(&st);
    refresh_wallpapers(&st);
    refresh_audio_info(&st);
    refresh_wifi_status(&st);

    st.fast_timer_id = g_timeout_add(250, initial_cpu_tick, &st);
    st.stats_timer_id = g_timeout_add_seconds(1, update_stats, &st);

    gtk_widget_show_all(st.window);
    gtk_main();

    return 0;
}
