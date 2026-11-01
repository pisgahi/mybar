#ifndef MEMORY_H
#define MEMORY_H

#include <gtk/gtk.h>
#include <sys/sysinfo.h>

typedef struct sysinfo ram_info;

GtkWidget *ram_info_widget(void);

#endif
