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

GtkWidget *clock_create(void) {
  GtkWidget *label = gtk_label_new(NULL);
  char buffer[32];

  format_clock(buffer, sizeof(buffer));
  gtk_label_set_text(GTK_LABEL(label), buffer);

  return label;
}
