#include "modules/memory.h"
#include <stdio.h>

// Parse /proc/meminfo directly
static void get_mem_info_proc(double *total_gb, double *used_gb) {
  FILE *fp = fopen("/proc/meminfo", "r");
  if (!fp) {
    *total_gb = 0;
    *used_gb = 0;
    return;
  }

  unsigned long mem_total_kb = 0;
  unsigned long mem_avail_kb = 0;
  char line[256];

  while (fgets(line, sizeof(line), fp)) {
    if (sscanf(line, "MemTotal: %lu kB", &mem_total_kb) == 1) {
      continue;
    }
    if (sscanf(line, "MemAvailable: %lu kB", &mem_avail_kb) == 1) {
      continue;
    }
  }
  fclose(fp);

  // Convert kB to GiB (1024 * 1024 KB = 1 GiB)
  *total_gb = (double)mem_total_kb / (1024.0 * 1024.0);
  double avail_gb = (double)mem_avail_kb / (1024.0 * 1024.0);
  *used_gb = *total_gb - avail_gb;
}

// Update the memory label with the latest values
static void update_mem_label(GtkLabel *label) {
  double total_ram = 0.0;
  double used_ram = 0.0;

  get_mem_info_proc(&total_ram, &used_ram);

  // Below is for show total used/available
  //  gchar *text = g_strdup_printf("%.1f GiB / %.1f GiB", used_ram, total_ram);

  gchar *text = g_strdup_printf("󰍛 %.1fGiB", used_ram, total_ram);

  gtk_label_set_text(label, text);
  g_free(text);
}

static gboolean update_memory(gpointer user_data) {
  update_mem_label(GTK_LABEL(user_data));

  return G_SOURCE_CONTINUE;
}

static void remove_memory_timer(gpointer data, GObject *object) {
  guint source_id = GPOINTER_TO_UINT(data);
  g_source_remove(source_id);
}

GtkWidget *ram_info_widget(void) {
  GtkWidget *label = gtk_label_new(NULL);

  // Set the initial memory information
  update_mem_label(GTK_LABEL(label));

  // Refresh memory information every 2 seconds
  guint source_id = g_timeout_add_seconds(2, update_memory, label);

  g_object_weak_ref(G_OBJECT(label), remove_memory_timer,
                    GUINT_TO_POINTER(source_id));

  return label;
}
