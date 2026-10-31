#include "bar.h"

static void print_hello(GtkWidget *widget, gpointer data) {
  g_print("Mybar\n");
}

GtkWidget *bar_create(GtkApplication *app) {
  GtkWidget *window;
  GtkWidget *button;

  window = gtk_application_window_new(app);

  gtk_window_set_title(GTK_WINDOW(window), "MyBar");
  gtk_window_set_default_size(GTK_WINDOW(window), 200, 200);

  button = gtk_button_new_with_label("Hello Mybar");

  gtk_widget_set_halign(button, GTK_ALIGN_CENTER);
  gtk_widget_set_valign(button, GTK_ALIGN_CENTER);

  g_signal_connect(button, "clicked", G_CALLBACK(print_hello), NULL);

  gtk_window_set_child(GTK_WINDOW(window), button);

  return window;
}
