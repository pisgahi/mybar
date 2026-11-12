#include "modules/volume.h"

#include <stdio.h>
#include <string.h>

#define VOLUME_UPDATE_INTERVAL 1

typedef struct {
  GtkLabel *label;
  guint timer_id;
} VolumeState;

static int parse_volume(const char *output) {
  if (output == NULL)
    return -1;

  const char *percent = strchr(output, '%');

  if (percent == NULL)
    return -1;

  const char *start = percent;

  while (start > output && g_ascii_isdigit(start[-1]))
    start--;

  if (start == percent)
    return -1;

  return (int)g_ascii_strtoll(start, NULL, 10);
}

static int get_volume_from_command(char *argv[]) {
  char *output = NULL;
  int exit_status = 0;
  GError *error = NULL;

  gboolean success = g_spawn_sync(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL,
                                  NULL, &output, NULL, &exit_status, &error);

  if (!success) {
    g_clear_error(&error);
    g_free(output);
    return -1;
  }

  success = g_spawn_check_wait_status(exit_status, &error);

  if (!success) {
    g_clear_error(&error);
    g_free(output);
    return -1;
  }

  int volume = parse_volume(output);
  g_free(output);

  return volume;
}

static int get_volume(void) {
  char *pactl_args[] = {"pactl", "get-sink-volume", "@DEFAULT_SINK@", NULL};

  int volume = get_volume_from_command(pactl_args);

  if (volume >= 0)
    return volume;

  char *amixer_args[] = {"amixer", "get", "Master", NULL};

  return get_volume_from_command(amixer_args);
}

static gboolean update_volume(gpointer user_data) {
  VolumeState *state = user_data;

  int volume = get_volume();

  char text[32];

  if (volume < 0)
    snprintf(text, sizeof(text), "N/A");
  else
    snprintf(text, sizeof(text), " %d%%", volume);

  gtk_label_set_text(state->label, text);

  return G_SOURCE_CONTINUE;
}

static void cleanup_volume(gpointer data) {
  VolumeState *state = data;

  if (state->timer_id != 0)
    g_source_remove(state->timer_id);

  g_free(state);
}

GtkWidget *volume_create(void) {
  GtkWidget *label = gtk_label_new("N/A");

  VolumeState *state = g_new0(VolumeState, 1);
  state->label = GTK_LABEL(label);

  update_volume(state);

  state->timer_id =
      g_timeout_add_seconds(VOLUME_UPDATE_INTERVAL, update_volume, state);

  g_object_set_data_full(G_OBJECT(label), "volume-state", state,
                         cleanup_volume);

  return label;
}
