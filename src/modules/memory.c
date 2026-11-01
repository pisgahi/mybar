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

GtkWidget *ram_info_widget(void) {
  GtkWidget *label = gtk_label_new(NULL);

  double total_ram = 0.0;
  double used_ram = 0.0;

  // 1. Fetch RAM info using procfs calculation matching Waybar
  get_mem_info_proc(&total_ram, &used_ram);

  // 2. Format the text string with 1 decimal places using GiB
  gchar *text = g_strdup_printf("%.1f GiB / %.1f GiB", used_ram, total_ram);

  // 3. Apply text to the label and free temporary string
  gtk_label_set_text(GTK_LABEL(label), text);
  g_free(text);

  return label;
}
