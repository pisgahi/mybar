#include "bar.h"
#include "modules/clock.h"
#include "modules/memory.h"
#include <gtk4-layer-shell.h>

static void load_css(void) {
  GtkCssProvider *provider;

  provider = gtk_css_provider_new();

  gtk_css_provider_load_from_path(provider, "resources/style.css");

  gtk_style_context_add_provider_for_display(
      gdk_display_get_default(), GTK_STYLE_PROVIDER(provider),
      GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);

  g_object_unref(provider);
}

GtkWidget *bar_create(GtkApplication *app) {
  GtkWidget *window;
  GtkWidget *container;
  GtkWidget *memory;
  GtkWidget *clock;

  window = gtk_application_window_new(app);

  // Initialize Wayland layer shell
  gtk_layer_init_for_window(GTK_WINDOW(window));

  load_css();

  // Configure layer
  gtk_layer_set_layer(GTK_WINDOW(window), GTK_LAYER_SHELL_LAYER_TOP);

  // Anchor window to screen edges
  gtk_layer_set_anchor(GTK_WINDOW(window), GTK_LAYER_SHELL_EDGE_BOTTOM,
                       TRUE); // For displaying bar at bottom

  // Make sure the bar goes to both edges of the width (horizontal screen edges)
  gtk_layer_set_anchor(GTK_WINDOW(window), GTK_LAYER_SHELL_EDGE_LEFT, TRUE);
  gtk_layer_set_anchor(GTK_WINDOW(window), GTK_LAYER_SHELL_EDGE_RIGHT, TRUE);

  /* Reserve screen space (make sure wayland makes the bars display area
  exclusive to mybar) */
  gtk_layer_auto_exclusive_zone_enable(GTK_WINDOW(window));

  // Identify our layer-shell surface
  gtk_layer_set_namespace(GTK_WINDOW(window), "mybar");

  // Configure window
  gtk_window_set_title(GTK_WINDOW(window), "MyBar");
  gtk_window_set_default_size(GTK_WINDOW(window), -1, 24);

  // Main container for bar modules
  container = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  // Align the container to the right side of the window
  gtk_widget_set_halign(container, GTK_ALIGN_END);

  // Memory module
  memory = ram_info_widget();
  gtk_box_append(GTK_BOX(container), memory);

  // Clock module
  clock = clock_create();
  gtk_box_append(GTK_BOX(container), clock);

  gtk_window_set_child(GTK_WINDOW(window), container);

  return window;
}
