#include "modules/tray.h"

#include <gio/gio.h>
#include <string.h>

#define WATCHER_NAME "org.kde.StatusNotifierWatcher"
#define WATCHER_PATH "/StatusNotifierWatcher"
#define WATCHER_INTERFACE "org.kde.StatusNotifierWatcher"
#define ITEM_INTERFACE "org.kde.StatusNotifierItem"

#define TRAY_ICON_SIZE 16

typedef struct {
  char *service;
  char *object_path;
} TrayItem;

typedef struct {
  GtkWidget *box;
  GDBusConnection *connection;
  guint registered_subscription;
  guint unregistered_subscription;
  gboolean refreshing;
} TrayState;

static void tray_item_free(gpointer data) {
  TrayItem *item = data;

  if (item == NULL)
    return;

  g_free(item->service);
  g_free(item->object_path);
  g_free(item);
}

static gboolean tray_call_item(TrayState *state, TrayItem *item,
                               const char *method) {
  GError *error = NULL;

  GVariant *reply = g_dbus_connection_call_sync(
      state->connection, item->service, item->object_path, ITEM_INTERFACE,
      method, g_variant_new("(ii)", 0, 0), NULL, G_DBUS_CALL_FLAGS_NONE, 1000,
      NULL, &error);

  if (reply == NULL) {
    g_warning("Tray: %s failed for %s: %s", method, item->service,
              error != NULL ? error->message : "unknown error");

    g_clear_error(&error);
    return FALSE;
  }

  g_variant_unref(reply);
  return TRUE;
}

static void tray_activate(GtkButton *button, gpointer user_data) {
  TrayItem *item = user_data;

  TrayState *state = g_object_get_data(
      G_OBJECT(gtk_widget_get_parent(GTK_WIDGET(button))), "tray-state");

  if (state == NULL)
    return;

  tray_call_item(state, item, "Activate");
}

static void tray_context_menu(GtkGestureClick *gesture, int n_press, double x,
                              double y, gpointer user_data) {
  (void)n_press;
  (void)x;
  (void)y;

  TrayItem *item = user_data;

  GtkWidget *button =
      gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(gesture));

  TrayState *state =
      g_object_get_data(G_OBJECT(gtk_widget_get_parent(button)), "tray-state");

  if (state == NULL)
    return;

  tray_call_item(state, item, "ContextMenu");
}

static GdkTexture *tray_texture_from_variant(GVariant *pixmaps) {
  GVariantIter iter;
  GVariant *bytes = NULL;
  int width = 0;
  int height = 0;

  GdkTexture *result = NULL;

  g_variant_iter_init(&iter, pixmaps);

  while (g_variant_iter_next(&iter, "(ii@ay)", &width, &height, &bytes)) {
    gsize length = 0;

    const guint8 *source =
        g_variant_get_fixed_array(bytes, &length, sizeof(guint8));

    if (width <= 0 || height <= 0 || width > 4096 || height > 4096 ||
        length < (gsize)width * height * 4) {
      g_variant_unref(bytes);
      bytes = NULL;
      continue;
    }

    int rowstride = width * 4;

    guchar *pixels = g_malloc((gsize)rowstride * height);

    for (int y = 0; y < height; y++) {
      for (int x = 0; x < width; x++) {
        gsize offset = ((gsize)y * width + x) * 4;

        pixels[offset] = source[offset + 1];
        pixels[offset + 1] = source[offset + 2];
        pixels[offset + 2] = source[offset + 3];
        pixels[offset + 3] = source[offset];
      }
    }

    GBytes *pixel_bytes = g_bytes_new_take(pixels, (gsize)rowstride * height);

    result = GDK_TEXTURE(gdk_memory_texture_new(
        width, height, GDK_MEMORY_R8G8B8A8, pixel_bytes, rowstride));

    g_bytes_unref(pixel_bytes);
    g_variant_unref(bytes);
    bytes = NULL;

    if (result != NULL)
      break;
  }

  return result;
}

static GtkWidget *tray_create_icon(GVariant *properties) {
  GVariant *pixmaps = g_variant_lookup_value(properties, "IconPixmap",
                                             G_VARIANT_TYPE("a(iiay)"));

  if (pixmaps != NULL) {
    GdkTexture *texture = tray_texture_from_variant(pixmaps);
    g_variant_unref(pixmaps);

    if (texture != NULL) {
      GtkWidget *image = gtk_image_new_from_paintable(GDK_PAINTABLE(texture));

      g_object_unref(texture);

      gtk_image_set_pixel_size(GTK_IMAGE(image), TRAY_ICON_SIZE);

      return image;
    }
  }

  const char *icon_name = NULL;

  if (g_variant_lookup(properties, "IconName", "&s", &icon_name) &&
      icon_name != NULL && icon_name[0] != '\0') {
    GtkWidget *image = gtk_image_new_from_icon_name(icon_name);

    gtk_image_set_pixel_size(GTK_IMAGE(image), TRAY_ICON_SIZE);

    return image;
  }

  return gtk_image_new_from_icon_name("application-x-executable");
}

static TrayItem *tray_item_from_string(const char *registered_item) {
  if (registered_item == NULL || registered_item[0] == '\0')
    return NULL;

  TrayItem *item = g_new0(TrayItem, 1);

  const char *separator = strchr(registered_item, '/');

  if (separator == NULL) {
    item->service = g_strdup(registered_item);
    item->object_path = g_strdup("/StatusNotifierItem");
  } else {
    item->service = g_strndup(registered_item, separator - registered_item);

    item->object_path = g_strdup(separator);
  }

  return item;
}

static GVariant *tray_get_properties(TrayState *state, TrayItem *item) {
  GError *error = NULL;

  GVariant *reply = g_dbus_connection_call_sync(
      state->connection, item->service, item->object_path,
      "org.freedesktop.DBus.Properties", "GetAll",
      g_variant_new("(s)", ITEM_INTERFACE), G_VARIANT_TYPE("(a{sv})"),
      G_DBUS_CALL_FLAGS_NONE, 1000, NULL, &error);

  if (reply == NULL) {
    g_warning("Tray: could not read properties from %s: %s", item->service,
              error != NULL ? error->message : "unknown error");

    g_clear_error(&error);
    return NULL;
  }

  GVariant *properties = NULL;
  g_variant_get(reply, "(@a{sv})", &properties);

  g_variant_unref(reply);

  return properties;
}

static void tray_add_item(TrayState *state, const char *registered_item) {
  TrayItem *item = tray_item_from_string(registered_item);

  if (item == NULL)
    return;

  GVariant *properties = tray_get_properties(state, item);

  if (properties == NULL) {
    tray_item_free(item);
    return;
  }

  const char *status = NULL;

  if (g_variant_lookup(properties, "Status", "&s", &status) &&
      g_strcmp0(status, "Passive") == 0) {
    g_variant_unref(properties);
    tray_item_free(item);
    return;
  }

  GtkWidget *button = gtk_button_new();
  GtkWidget *image = tray_create_icon(properties);

  gtk_button_set_child(GTK_BUTTON(button), image);
  gtk_button_set_has_frame(GTK_BUTTON(button), FALSE);
  gtk_widget_set_valign(button, GTK_ALIGN_CENTER);

  const char *title = NULL;

  if (g_variant_lookup(properties, "Title", "&s", &title) && title != NULL &&
      title[0] != '\0') {
    gtk_widget_set_tooltip_text(button, title);
  }

  g_object_set_data_full(G_OBJECT(button), "tray-item", item, tray_item_free);

  g_signal_connect(button, "clicked", G_CALLBACK(tray_activate), item);

  GtkGesture *gesture = gtk_gesture_click_new();

  gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(gesture),
                                GDK_BUTTON_SECONDARY);

  g_signal_connect(gesture, "pressed", G_CALLBACK(tray_context_menu), item);

  gtk_widget_add_controller(button, GTK_EVENT_CONTROLLER(gesture));

  /* Add new tray icons to the left of existing icons. */
  gtk_box_prepend(GTK_BOX(state->box), button);

  g_variant_unref(properties);
}

static void tray_remove_all(TrayState *state) {
  GtkWidget *child = gtk_widget_get_first_child(state->box);

  while (child != NULL) {
    GtkWidget *next = gtk_widget_get_next_sibling(child);

    gtk_box_remove(GTK_BOX(state->box), child);

    child = next;
  }
}

static void tray_refresh(TrayState *state) {
  if (state->refreshing)
    return;

  state->refreshing = TRUE;

  tray_remove_all(state);

  GError *error = NULL;

  GVariant *reply = g_dbus_connection_call_sync(
      state->connection, WATCHER_NAME, WATCHER_PATH,
      "org.freedesktop.DBus.Properties", "Get",
      g_variant_new("(ss)", WATCHER_INTERFACE, "RegisteredStatusNotifierItems"),
      G_VARIANT_TYPE("(v)"), G_DBUS_CALL_FLAGS_NONE, 1000, NULL, &error);

  if (reply == NULL) {
    g_warning("Tray: could not retrieve registered items: %s",
              error != NULL ? error->message : "unknown error");

    g_clear_error(&error);
    state->refreshing = FALSE;
    return;
  }

  /* The 'v' format returns the contained value directly. */
  GVariant *items = NULL;
  g_variant_get(reply, "(v)", &items);

  if (items == NULL || !g_variant_is_of_type(items, G_VARIANT_TYPE("as"))) {
    g_warning("Tray: watcher returned an unexpected item list");

    g_clear_pointer(&items, g_variant_unref);
    g_variant_unref(reply);

    state->refreshing = FALSE;
    return;
  }

  GVariantIter iter;
  const char *registered_item = NULL;

  g_variant_iter_init(&iter, items);

  while (g_variant_iter_next(&iter, "&s", &registered_item))
    tray_add_item(state, registered_item);

  g_variant_unref(items);
  g_variant_unref(reply);

  state->refreshing = FALSE;
}

static void tray_watcher_changed(GDBusConnection *connection,
                                 const char *sender_name,
                                 const char *object_path,
                                 const char *interface_name,
                                 const char *signal_name, GVariant *parameters,
                                 gpointer user_data) {
  (void)connection;
  (void)sender_name;
  (void)object_path;
  (void)interface_name;
  (void)signal_name;
  (void)parameters;

  tray_refresh(user_data);
}

static void tray_cleanup(gpointer data, GObject *object) {
  (void)object;

  TrayState *state = data;

  if (state->registered_subscription != 0) {
    g_dbus_connection_signal_unsubscribe(state->connection,
                                         state->registered_subscription);
  }

  if (state->unregistered_subscription != 0) {
    g_dbus_connection_signal_unsubscribe(state->connection,
                                         state->unregistered_subscription);
  }

  g_clear_object(&state->connection);

  g_free(state);
}

GtkWidget *tray_create(void) {
  GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);

  TrayState *state = g_new0(TrayState, 1);

  state->box = box;

  g_object_set_data(G_OBJECT(box), "tray-state", state);

  GError *error = NULL;

  state->connection = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, &error);

  if (state->connection == NULL) {
    g_warning("Tray: could not connect to session bus: %s",
              error != NULL ? error->message : "unknown error");

    g_clear_error(&error);
    g_free(state);

    return box;
  }

  const char *host_name = g_dbus_connection_get_unique_name(state->connection);

  GVariant *reply = g_dbus_connection_call_sync(
      state->connection, WATCHER_NAME, WATCHER_PATH, WATCHER_INTERFACE,
      "RegisterStatusNotifierHost", g_variant_new("(s)", host_name), NULL,
      G_DBUS_CALL_FLAGS_NONE, 1000, NULL, &error);

  if (reply == NULL) {
    g_warning("Tray: could not register as a host: %s",
              error != NULL ? error->message : "unknown error");

    g_clear_error(&error);
  } else {
    g_variant_unref(reply);
  }

  state->registered_subscription = g_dbus_connection_signal_subscribe(
      state->connection, WATCHER_NAME, WATCHER_INTERFACE,
      "StatusNotifierItemRegistered", WATCHER_PATH, NULL,
      G_DBUS_SIGNAL_FLAGS_NONE, tray_watcher_changed, state, NULL);

  state->unregistered_subscription = g_dbus_connection_signal_subscribe(
      state->connection, WATCHER_NAME, WATCHER_INTERFACE,
      "StatusNotifierItemUnregistered", WATCHER_PATH, NULL,
      G_DBUS_SIGNAL_FLAGS_NONE, tray_watcher_changed, state, NULL);

  g_object_weak_ref(G_OBJECT(box), tray_cleanup, state);

  tray_refresh(state);

  return box;
}
