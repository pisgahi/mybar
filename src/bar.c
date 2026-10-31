#include "bar.h"
#include <gtk4-layer-shell.h>

static void print_hello(GtkWidget *widget, gpointer data) {
  g_print("Mybar\n");
}

GtkWidget *bar_create(GtkApplication *app) {
  GtkWidget *window;
  GtkWidget *button;

  window = gtk_application_window_new(app);

  // Initialize Wayland layer shell
  gtk_layer_init_for_window(GTK_WINDOW(window));

  // Configure layer
  gtk_layer_set_layer(GTK_WINDOW(window), GTK_LAYER_SHELL_LAYER_TOP);

  // Anchor window to screen edges
  gtk_layer_set_anchor(GTK_WINDOW(window), GTK_LAYER_SHELL_EDGE_BOTTOM,
                       TRUE); // For displayign bar at bottom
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
  gtk_window_set_default_size(GTK_WINDOW(window), -1, 16);

  // Temporary test widget
  // button = gtk_button_new_with_label("MyBar");
  // gtk_window_set_child(GTK_WINDOW(window), button);

  return window;
}
