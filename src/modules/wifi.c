#include "modules/wifi.h"

#include <dirent.h>
#include <linux/wireless.h>
#include <net/if_arp.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

// Check whether a wireless interface is connected to an access point
static int check_wifi_interface(int socket_fd, const char *interface) {
  struct iwreq request = {0};

  strncpy(request.ifr_name, interface, IFNAMSIZ - 1);

  if (ioctl(socket_fd, SIOCGIWAP, &request) < 0)
    return -1;

  const unsigned char *address =
      (const unsigned char *)request.u.ap_addr.sa_data;

  // A zero MAC address means the interface is not associated
  for (int i = 0; i < 6; i++) {
    if (address[i] != 0)
      return 1;
  }

  return 0;
}

// Find wireless interfaces and check their connection status
static int get_wifi_status(void) {
  DIR *dir = opendir("/sys/class/net/");

  if (dir == NULL)
    return -1;

  int socket_fd = socket(AF_INET, SOCK_DGRAM, 0);

  if (socket_fd < 0) {
    closedir(dir);
    return -1;
  }

  struct dirent *entry;
  gboolean found_interface = FALSE;
  gboolean check_failed = FALSE;
  int connected = 0;

  while ((entry = readdir(dir)) != NULL) {
    char path[256];

    snprintf(path, sizeof(path), "/sys/class/net/%s/wireless", entry->d_name);

    DIR *wireless_dir = opendir(path);

    if (wireless_dir == NULL)
      continue;

    closedir(wireless_dir);
    found_interface = TRUE;

    int status = check_wifi_interface(socket_fd, entry->d_name);

    if (status == 1) {
      connected = 1;
      break;
    }

    if (status == -1)
      check_failed = TRUE;
  }

  close(socket_fd);
  closedir(dir);

  if (connected)
    return 1;

  if (check_failed || !found_interface)
    return -1;

  return 0;
}

// Update the Wi-Fi label with the current connection status
static void update_wifi_label(GtkLabel *label) {
  int status = get_wifi_status();

  if (status == 1)
    gtk_label_set_text(label, "Connected");
  else if (status == 0)
    gtk_label_set_text(label, "Disconnected");
  else
    gtk_label_set_text(label, "Unavailable");
}

static gboolean update_wifi(gpointer user_data) {
  update_wifi_label(GTK_LABEL(user_data));

  return G_SOURCE_CONTINUE;
}

static void remove_wifi_timer(gpointer data, GObject *object) {
  guint source_id = GPOINTER_TO_UINT(data);
  g_source_remove(source_id);
}

GtkWidget *wifi_create(void) {
  GtkWidget *label = gtk_label_new(NULL);

  // Set the initial Wi-Fi connection status
  update_wifi_label(GTK_LABEL(label));

  // Refresh Wi-Fi status every 5 seconds
  guint source_id = g_timeout_add_seconds(5, update_wifi, label);

  g_object_weak_ref(G_OBJECT(label), remove_wifi_timer,
                    GUINT_TO_POINTER(source_id));

  return label;
}
