#include "bar.h"

#include "modules/clock.h"
#include "modules/memory.h"
#include "modules/workspace.h"

#include <gtk4-layer-shell.h>

static void load_css(void) {
  static gboolean loaded = FALSE;

  if (loaded)
    return;

  GtkCssProvider *provider = gtk_css_provider_new();

  gtk_css_provider_load_from_path(provider, "resources/styles.css");

  gtk_style_context_add_provider_for_display(
      gdk_display_get_default(), GTK_STYLE_PROVIDER(provider),
      GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);

  g_object_unref(provider);
  loaded = TRUE;
}

GtkWidget *bar_create(GtkApplication *app, GdkMonitor *monitor) {
  const char *output = gdk_monitor_get_connector(monitor);

  if (output == NULL) {
    g_warning("Cannot create bar: monitor connector name is unavailable");
    return NULL;
  }

  GtkWidget *window = gtk_application_window_new(app);

  gtk_layer_init_for_window(GTK_WINDOW(window));

  /* Pin this bar to the monitor it was created for. */
  gtk_layer_set_monitor(GTK_WINDOW(window), monitor);
  gtk_layer_set_layer(GTK_WINDOW(window), GTK_LAYER_SHELL_LAYER_TOP);

  gtk_layer_set_anchor(GTK_WINDOW(window), GTK_LAYER_SHELL_EDGE_BOTTOM, TRUE);

  gtk_layer_set_anchor(GTK_WINDOW(window), GTK_LAYER_SHELL_EDGE_LEFT, TRUE);

  gtk_layer_set_anchor(GTK_WINDOW(window), GTK_LAYER_SHELL_EDGE_RIGHT, TRUE);

  gtk_layer_auto_exclusive_zone_enable(GTK_WINDOW(window));
  gtk_layer_set_namespace(GTK_WINDOW(window), "mybar");

  gtk_window_set_title(GTK_WINDOW(window), "MyBar");
  gtk_window_set_default_size(GTK_WINDOW(window), -1, 24);

  GtkWidget *container = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);

  gtk_widget_set_halign(container, GTK_ALIGN_END);

  /* Each bar receives the connector name of its own monitor. */
  gtk_box_append(GTK_BOX(container), workspace_create(output));

  GtkWidget *memory = ram_info_widget();
  gtk_box_append(GTK_BOX(container), memory);

  GtkWidget *clock = clock_create();
  gtk_box_append(GTK_BOX(container), clock);

  gtk_window_set_child(GTK_WINDOW(window), container);

  load_css();

  return window;
}
