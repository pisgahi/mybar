#include "modules/clock.h"

time_t get_clock(void) { return time(NULL); }

struct tm *get_local_time(void) {
  time_t current_time = get_clock();
  return localtime(&current_time);
}

void format_clock(char *buffer, size_t buffer_size) {
  struct tm *local_time = get_local_time();
  strftime(buffer, buffer_size, "%a %b %d %I:%M%p", local_time);
}

static void update_clock_label(GtkLabel *label) {
  char buffer[32];

  format_clock(buffer, sizeof(buffer));
  gtk_label_set_text(label, buffer);
}

static gboolean update_clock(gpointer user_data) {
  GtkLabel *label = GTK_LABEL(user_data);

  update_clock_label(label);

  return G_SOURCE_CONTINUE;
}

static void remove_clock_timer(gpointer data, GObject *object) {
  guint source_id = GPOINTER_TO_UINT(data);
  g_source_remove(source_id);
}

GtkWidget *clock_create(void) {
  GtkWidget *label = gtk_label_new(NULL);

  update_clock_label(GTK_LABEL(label));

  gtk_label_set_single_line_mode(GTK_LABEL(label), TRUE);
  gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_END);
  gtk_label_set_max_width_chars(GTK_LABEL(label), 20);

  guint source_id = g_timeout_add_seconds(1, update_clock, label);

  g_object_weak_ref(G_OBJECT(label), remove_clock_timer,
                    GUINT_TO_POINTER(source_id));

  return label;
}
