#include "bar.h"

#include "modules/clock.h"
#include "modules/memory.h"
#include "modules/power.h"
#include "modules/tray.h"
#include "modules/volume.h"
#include "modules/wifi.h"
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

  // Pin mybar to the top
  gtk_layer_set_anchor(GTK_WINDOW(window), GTK_LAYER_SHELL_EDGE_TOP, TRUE);

  gtk_layer_set_anchor(GTK_WINDOW(window), GTK_LAYER_SHELL_EDGE_LEFT, TRUE);

  gtk_layer_set_anchor(GTK_WINDOW(window), GTK_LAYER_SHELL_EDGE_RIGHT, TRUE);

  gtk_layer_auto_exclusive_zone_enable(GTK_WINDOW(window));
  gtk_layer_set_namespace(GTK_WINDOW(window), "mybar");

  gtk_window_set_title(GTK_WINDOW(window), "MyBar");
  gtk_window_set_default_size(GTK_WINDOW(window), -1, 26);

  /* make two separate containers so workspaces go left and stuff goes right */
  GtkWidget *left_side_container = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  GtkWidget *right_side_container = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);

  // Add the icon to the left side of the bar
  GtkWidget *distro_icon = gtk_label_new("");
  gtk_widget_add_css_class(distro_icon, "distro-icon");
  gtk_box_append(GTK_BOX(left_side_container), distro_icon);

  /* Each bar receives the connector name of its own monitor. */
  GtkWidget *workspaces = workspace_create(output);
  gtk_widget_add_css_class(workspaces, "workspaces");
  gtk_box_append(GTK_BOX(left_side_container), workspaces);

  /* throw memory and clock into the right side container */
  GtkWidget *tray = tray_create();
  gtk_widget_add_css_class(tray, "tray");
  gtk_box_append(GTK_BOX(right_side_container), tray);

  GtkWidget *volume = volume_create();
  gtk_widget_add_css_class(volume, "volume");
  gtk_box_append(GTK_BOX(right_side_container), volume);

  GtkWidget *memory = ram_info_widget();
  gtk_widget_add_css_class(memory, "memory");
  gtk_box_append(GTK_BOX(right_side_container), memory);

  GtkWidget *wifi = wifi_create();
  gtk_widget_add_css_class(wifi, "network");
  gtk_box_append(GTK_BOX(right_side_container), wifi);

  GtkWidget *power = power_create();
  gtk_widget_add_css_class(power, "battery");
  gtk_box_append(GTK_BOX(right_side_container), power);

  GtkWidget *clock = clock_create();
  gtk_widget_add_css_class(clock, "clock");
  gtk_label_set_ellipsize(GTK_LABEL(clock), PANGO_ELLIPSIZE_END);
  gtk_label_set_max_width_chars(GTK_LABEL(clock), 20);
  gtk_box_append(GTK_BOX(right_side_container), clock);

  /* use center box to actually split them left and right on the bar */
  GtkWidget *main_box = gtk_center_box_new();

  gtk_center_box_set_start_widget(GTK_CENTER_BOX(main_box),
                                  left_side_container);

  gtk_center_box_set_end_widget(GTK_CENTER_BOX(main_box), right_side_container);

  gtk_window_set_child(GTK_WINDOW(window), main_box);

  load_css();

  return window;
}
