#include <gtk/gtk.h>

#include "bar.h"

static void activate(GtkApplication *app, gpointer user_data) {
  (void)user_data;

  GdkDisplay *display = gdk_display_get_default();

  if (display == NULL) {
    g_warning("Could not get the default display");
    return;
  }

  /*
   * Create one bar for every monitor GTK detects.
   * Each bar receives its monitor so its workspace module
   * can display the workspaces belonging to that output.
   */
  GListModel *monitors = gdk_display_get_monitors(display);
  guint monitor_count = g_list_model_get_n_items(monitors);

  for (guint i = 0; i < monitor_count; i++) {
    GdkMonitor *monitor = g_list_model_get_item(monitors, i);

    if (monitor == NULL)
      continue;

    GtkWidget *window = bar_create(app, monitor);

    if (window != NULL)
      gtk_window_present(GTK_WINDOW(window));

    g_object_unref(monitor);
  }

  if (monitor_count == 0)
    g_warning("No monitors detected");
}

int main(int argc, char **argv) {
  GtkApplication *app =
      gtk_application_new("com.app.mybar", G_APPLICATION_DEFAULT_FLAGS);

  g_signal_connect(app, "activate", G_CALLBACK(activate), NULL);

  int status = g_application_run(G_APPLICATION(app), argc, argv);

  g_object_unref(app);

  return status;
}
