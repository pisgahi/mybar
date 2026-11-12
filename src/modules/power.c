#include "modules/power.h"

#include <dirent.h>
#include <stdio.h>
#include <string.h>

#define POWER_SUPPLY_PATH "/sys/class/power_supply/"

// Find the battery and read its current percentage
static int get_battery_percentage(void) {
  DIR *dir = opendir(POWER_SUPPLY_PATH);

  if (dir == NULL)
    return -1;

  struct dirent *entry;
  int percentage = -1;

  while ((entry = readdir(dir)) != NULL) {
    char path[256];

    snprintf(path, sizeof(path), POWER_SUPPLY_PATH "%s/type", entry->d_name);

    FILE *fp = fopen(path, "r");

    if (fp == NULL)
      continue;

    char type[32] = {0};
    fgets(type, sizeof(type), fp);
    fclose(fp);

    if (strcmp(type, "Battery\n") != 0)
      continue;

    snprintf(path, sizeof(path), POWER_SUPPLY_PATH "%s/capacity",
             entry->d_name);

    fp = fopen(path, "r");

    if (fp == NULL)
      continue;

    if (fscanf(fp, "%d", &percentage) != 1)
      percentage = -1;

    fclose(fp);

    break;
  }

  closedir(dir);

  return percentage;
}

// Update the power label with the latest battery percentage
static void update_power_label(GtkLabel *label) {
  int percentage = get_battery_percentage();

  char text[32];

  if (percentage < 0)
    snprintf(text, sizeof(text), "N/A");
  else
    snprintf(text, sizeof(text), "󰁹 %d%%", percentage);

  gtk_label_set_text(label, text);
}

static gboolean update_power(gpointer user_data) {
  update_power_label(GTK_LABEL(user_data));

  return G_SOURCE_CONTINUE;
}

static void remove_power_timer(gpointer data, GObject *object) {
  guint source_id = GPOINTER_TO_UINT(data);
  g_source_remove(source_id);
}

GtkWidget *power_create(void) {
  GtkWidget *label = gtk_label_new(NULL);

  update_power_label(GTK_LABEL(label));

  // Refresh battery percentage every 30 seconds
  guint source_id = g_timeout_add_seconds(30, update_power, label);

  g_object_weak_ref(G_OBJECT(label), remove_power_timer,
                    GUINT_TO_POINTER(source_id));

  return label;
}
