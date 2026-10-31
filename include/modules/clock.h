#ifndef CLOCK_H
#define CLOCK_H

#include <gtk/gtk.h>
#include <time.h>

time_t get_clock(void);
struct tm *get_local_time(void);
void format_clock(char *buffer, size_t buffer_size);
GtkWidget *clock_create(void);

#endif
