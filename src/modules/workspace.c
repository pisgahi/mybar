#include "modules/workspace.h"

#include <errno.h>
#include <fcntl.h>
#include <glib-unix.h>
#include <json-glib/json-glib.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#define LINE_SIZE 16384
#define READ_SIZE 4096

typedef struct {
  guint64 id;
  int index;
  gboolean active;
  gboolean focused;
  char *output;
} Workspace;

typedef struct {
  guint64 id;
  guint64 workspace_id;
  gboolean has_workspace;
  char *title;
} WindowInfo;

typedef struct {
  GtkWidget *box;
  GArray *workspaces;
  GArray *windows;
  char *bar_output;
  guint64 focused_window_id;
  gboolean has_focused_window;
  int socket_fd;
  guint source_id;
  char line[LINE_SIZE];
  size_t line_length;
} WorkspaceState;

static gint compare_workspaces(gconstpointer a, gconstpointer b) {
  const Workspace *wa = a;
  const Workspace *wb = b;

  if (wa->index < wb->index)
    return -1;

  if (wa->index > wb->index)
    return 1;

  return 0;
}

static void clear_workspaces(WorkspaceState *state) {
  for (guint i = 0; i < state->workspaces->len; i++) {
    Workspace *workspace = &g_array_index(state->workspaces, Workspace, i);

    g_free(workspace->output);
  }

  g_array_set_size(state->workspaces, 0);
}

static void clear_windows(WorkspaceState *state) {
  for (guint i = 0; i < state->windows->len; i++) {
    WindowInfo *window = &g_array_index(state->windows, WindowInfo, i);

    g_free(window->title);
  }

  g_array_set_size(state->windows, 0);
}

static Workspace *find_workspace(WorkspaceState *state, guint64 id) {
  for (guint i = 0; i < state->workspaces->len; i++) {
    Workspace *workspace = &g_array_index(state->workspaces, Workspace, i);

    if (workspace->id == id)
      return workspace;
  }

  return NULL;
}

static WindowInfo *find_window(WorkspaceState *state, guint64 id) {
  for (guint i = 0; i < state->windows->len; i++) {
    WindowInfo *window = &g_array_index(state->windows, WindowInfo, i);

    if (window->id == id)
      return window;
  }

  return NULL;
}

/*
 * Send the workspace ID to Niri over a separate IPC connection.
 * Using the ID avoids relying on the workspace's current index,
 * which can change when workspaces are reordered.
 */
static void on_workspace_clicked(GtkButton *button, gpointer user_data) {
  (void)button;

  guint64 workspace_id = *(guint64 *)user_data;
  const char *socket_path = getenv("NIRI_SOCKET");

  if (socket_path == NULL || socket_path[0] == '\0') {
    g_warning("NIRI_SOCKET is not set");
    return;
  }

  int fd = socket(AF_UNIX, SOCK_STREAM, 0);

  if (fd == -1) {
    g_warning("Could not create Niri IPC socket: %s", strerror(errno));
    return;
  }

  struct sockaddr_un address = {0};
  address.sun_family = AF_UNIX;

  if (strlen(socket_path) >= sizeof(address.sun_path)) {
    g_warning("Niri socket path is too long");
    close(fd);
    return;
  }

  g_strlcpy(address.sun_path, socket_path, sizeof(address.sun_path));

  if (connect(fd, (struct sockaddr *)&address, sizeof(address)) == -1) {
    g_warning("Could not connect to Niri: %s", strerror(errno));
    close(fd);
    return;
  }

  char request[128];

  int length = snprintf(
      request, sizeof(request),
      "{\"Action\":{\"FocusWorkspace\":{\"reference\":{\"Id\":%llu}}}}\n",
      (unsigned long long)workspace_id);

  if (length < 0 || (size_t)length >= sizeof(request)) {
    g_warning("Could not build workspace request");
    close(fd);
    return;
  }

  size_t sent = 0;

  while (sent < (size_t)length) {
    ssize_t result = write(fd, request + sent, (size_t)length - sent);

    if (result == -1 && errno == EINTR)
      continue;

    if (result <= 0) {
      g_warning("Could not send workspace request: %s",
                result == 0 ? "connection closed" : strerror(errno));
      close(fd);
      return;
    }

    sent += (size_t)result;
  }

  close(fd);
}

/*
 * Rebuild the buttons from the latest workspace state.
 * Each bar only displays workspaces assigned to its own output.
 */
static void refresh_workspaces(WorkspaceState *state) {
  GtkWidget *child;

  while ((child = gtk_widget_get_first_child(state->box)) != NULL)
    gtk_box_remove(GTK_BOX(state->box), child);

  g_array_sort(state->workspaces, compare_workspaces);

  for (guint i = 0; i < state->workspaces->len; i++) {
    Workspace *workspace = &g_array_index(state->workspaces, Workspace, i);

    if (g_strcmp0(workspace->output, state->bar_output) != 0)
      continue;

    char label[16];
    snprintf(label, sizeof(label), "%d", workspace->index);

    GtkWidget *button = gtk_button_new_with_label(label);

    gtk_widget_add_css_class(button, "workspace");

    if (workspace->active)
      gtk_widget_add_css_class(button, "workspace-active");

    /*
     * Keep the ID attached to the button so the click handler
     * can use it without depending on the array's current order.
     */
    guint64 *workspace_id = g_new(guint64, 1);
    *workspace_id = workspace->id;

    g_object_set_data_full(G_OBJECT(button), "workspace-id", workspace_id,
                           g_free);

    g_signal_connect(button, "clicked", G_CALLBACK(on_workspace_clicked),
                     workspace_id);

    gtk_box_append(GTK_BOX(state->box), button);
  }

  /* Show the title only on the output containing the focused window. */
  if (state->has_focused_window) {
    WindowInfo *window = find_window(state, state->focused_window_id);

    if (window != NULL && window->has_workspace && window->title != NULL) {
      Workspace *workspace = find_workspace(state, window->workspace_id);

      if (workspace != NULL &&
          g_strcmp0(workspace->output, state->bar_output) == 0) {
        GtkWidget *title = gtk_label_new(window->title);

        gtk_widget_add_css_class(title, "window-title");
        gtk_label_set_ellipsize(GTK_LABEL(title), PANGO_ELLIPSIZE_END);
        gtk_label_set_max_width_chars(GTK_LABEL(title), 40);

        gtk_box_append(GTK_BOX(state->box), title);
      }
    }
  }
}

/*
 * Niri sends the full workspace list when the event stream starts
 * and whenever the workspace layout changes.
 */
static void handle_workspaces_changed(WorkspaceState *state,
                                      JsonObject *event) {
  JsonArray *workspaces = json_object_get_array_member(event, "workspaces");

  if (workspaces == NULL)
    return;

  clear_workspaces(state);

  for (guint i = 0; i < json_array_get_length(workspaces); i++) {
    JsonObject *object = json_array_get_object_element(workspaces, i);

    if (object == NULL)
      continue;

    const char *output = NULL;

    if (json_object_has_member(object, "output") &&
        !JSON_NODE_HOLDS_NULL(json_object_get_member(object, "output"))) {
      output = json_object_get_string_member(object, "output");
    }

    Workspace workspace = {
        .id = (guint64)json_object_get_int_member(object, "id"),
        .index = (int)json_object_get_int_member(object, "idx"),
        .active = json_object_get_boolean_member(object, "is_active"),
        .focused = json_object_get_boolean_member(object, "is_focused"),
        .output = g_strdup(output),
    };

    g_array_append_val(state->workspaces, workspace);
  }

  refresh_workspaces(state);
}

/*
 * An activation event updates one output's active workspace.
 * Only a focused activation changes which workspace is globally focused.
 */
static void handle_workspace_activated(WorkspaceState *state,
                                       JsonObject *event) {
  guint64 id = (guint64)json_object_get_int_member(event, "id");
  gboolean focused = json_object_get_boolean_member(event, "focused");

  Workspace *activated = find_workspace(state, id);

  if (activated == NULL)
    return;

  char *activated_output = g_strdup(activated->output);

  for (guint i = 0; i < state->workspaces->len; i++) {
    Workspace *workspace = &g_array_index(state->workspaces, Workspace, i);

    if (g_strcmp0(workspace->output, activated_output) == 0)
      workspace->active = workspace->id == id;

    if (focused)
      workspace->focused = workspace->id == id;
  }

  g_free(activated_output);

  refresh_workspaces(state);
}

static void update_window(WorkspaceState *state, JsonObject *object) {
  guint64 id = (guint64)json_object_get_int_member(object, "id");

  WindowInfo *window = find_window(state, id);

  if (window == NULL) {
    WindowInfo new_window = {0};
    new_window.id = id;

    g_array_append_val(state->windows, new_window);

    window =
        &g_array_index(state->windows, WindowInfo, state->windows->len - 1);
  }

  g_free(window->title);
  window->title = NULL;
  window->has_workspace = FALSE;

  if (json_object_has_member(object, "title") &&
      !JSON_NODE_HOLDS_NULL(json_object_get_member(object, "title"))) {
    window->title = g_strdup(json_object_get_string_member(object, "title"));
  }

  if (json_object_has_member(object, "workspace_id") &&
      !JSON_NODE_HOLDS_NULL(json_object_get_member(object, "workspace_id"))) {
    window->workspace_id =
        (guint64)json_object_get_int_member(object, "workspace_id");
    window->has_workspace = TRUE;
  }

  if (json_object_get_boolean_member(object, "is_focused")) {
    state->focused_window_id = id;
    state->has_focused_window = TRUE;
  }
}

static void handle_windows_changed(WorkspaceState *state, JsonObject *event) {
  JsonArray *windows = json_object_get_array_member(event, "windows");

  if (windows == NULL)
    return;

  clear_windows(state);
  state->has_focused_window = FALSE;

  for (guint i = 0; i < json_array_get_length(windows); i++) {
    JsonObject *object = json_array_get_object_element(windows, i);

    if (object != NULL)
      update_window(state, object);
  }

  refresh_workspaces(state);
}

static void handle_window_opened_or_changed(WorkspaceState *state,
                                            JsonObject *event) {
  JsonObject *window = json_object_get_object_member(event, "window");

  if (window == NULL)
    return;

  update_window(state, window);
  refresh_workspaces(state);
}

static void handle_window_focus_changed(WorkspaceState *state,
                                        JsonObject *event) {
  if (!json_object_has_member(event, "id") ||
      JSON_NODE_HOLDS_NULL(json_object_get_member(event, "id"))) {
    state->has_focused_window = FALSE;
  } else {
    state->focused_window_id = (guint64)json_object_get_int_member(event, "id");
    state->has_focused_window = TRUE;
  }

  refresh_workspaces(state);
}

static void handle_window_closed(WorkspaceState *state, JsonObject *event) {
  guint64 id = (guint64)json_object_get_int_member(event, "id");

  for (guint i = 0; i < state->windows->len; i++) {
    WindowInfo *window = &g_array_index(state->windows, WindowInfo, i);

    if (window->id == id) {
      g_free(window->title);
      g_array_remove_index(state->windows, i);
      break;
    }
  }

  if (state->has_focused_window && state->focused_window_id == id)
    state->has_focused_window = FALSE;

  refresh_workspaces(state);
}

static void handle_event(WorkspaceState *state, const char *line) {
  JsonParser *parser = json_parser_new();
  GError *error = NULL;

  if (!json_parser_load_from_data(parser, line, -1, &error)) {
    g_warning("Could not parse Niri event: %s", error->message);
    g_clear_error(&error);
    g_object_unref(parser);
    return;
  }

  JsonNode *root = json_parser_get_root(parser);

  if (!JSON_NODE_HOLDS_OBJECT(root)) {
    g_object_unref(parser);
    return;
  }

  JsonObject *object = json_node_get_object(root);

  if (json_object_has_member(object, "WorkspacesChanged")) {
    handle_workspaces_changed(
        state, json_object_get_object_member(object, "WorkspacesChanged"));
  } else if (json_object_has_member(object, "WorkspaceActivated")) {
    handle_workspace_activated(
        state, json_object_get_object_member(object, "WorkspaceActivated"));
  } else if (json_object_has_member(object, "WindowsChanged")) {
    handle_windows_changed(
        state, json_object_get_object_member(object, "WindowsChanged"));
  } else if (json_object_has_member(object, "WindowOpenedOrChanged")) {
    handle_window_opened_or_changed(
        state, json_object_get_object_member(object, "WindowOpenedOrChanged"));
  } else if (json_object_has_member(object, "WindowFocusChanged")) {
    handle_window_focus_changed(
        state, json_object_get_object_member(object, "WindowFocusChanged"));
  } else if (json_object_has_member(object, "WindowClosed")) {
    handle_window_closed(state,
                         json_object_get_object_member(object, "WindowClosed"));
  }

  g_object_unref(parser);
}

/*
 * Read the event stream without blocking GTK's main loop.
 * Niri events are newline-delimited JSON, so keep incomplete lines
 * until the next read provides the rest.
 */
static gboolean on_niri_socket_ready(gint fd, GIOCondition condition,
                                     gpointer user_data) {
  WorkspaceState *state = user_data;

  if (condition & (G_IO_ERR | G_IO_NVAL)) {
    state->source_id = 0;
    return G_SOURCE_REMOVE;
  }

  char buffer[READ_SIZE];

  for (;;) {
    ssize_t bytes_read = read(fd, buffer, sizeof(buffer));

    if (bytes_read == -1 && errno == EINTR)
      continue;

    if (bytes_read == -1 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
      break;
    }

    if (bytes_read <= 0) {
      state->source_id = 0;
      return G_SOURCE_REMOVE;
    }

    for (ssize_t i = 0; i < bytes_read; i++) {
      char character = buffer[i];

      if (character == '\n') {
        state->line[state->line_length] = '\0';

        if (state->line_length > 0)
          handle_event(state, state->line);

        state->line_length = 0;
        continue;
      }

      if (state->line_length < LINE_SIZE - 1) {
        state->line[state->line_length++] = character;
      } else {
        /* Discard an oversized line rather than overflow the buffer. */
        state->line_length = 0;
      }
    }
  }

  return G_SOURCE_CONTINUE;
}

/*
 * The box owns the state through a weak reference. This lets us
 * release the socket and workspace data when the widget is finalized.
 */
static void destroy_workspace_state(gpointer user_data, GObject *object) {
  (void)object;

  WorkspaceState *state = user_data;

  if (state->source_id != 0)
    g_source_remove(state->source_id);

  if (state->socket_fd != -1)
    close(state->socket_fd);

  clear_workspaces(state);
  clear_windows(state);

  g_array_free(state->workspaces, TRUE);
  g_array_free(state->windows, TRUE);

  g_free(state->bar_output);
  g_free(state);
}

GtkWidget *workspace_create(const char *output) {
  if (output == NULL || output[0] == '\0') {
    g_warning("workspace_create requires a Niri output name");
    return gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  }

  WorkspaceState *state = g_new0(WorkspaceState, 1);

  state->box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  state->workspaces = g_array_new(FALSE, FALSE, sizeof(Workspace));
  state->windows = g_array_new(FALSE, FALSE, sizeof(WindowInfo));
  state->bar_output = g_strdup(output);
  state->socket_fd = -1;

  const char *socket_path = getenv("NIRI_SOCKET");

  if (socket_path == NULL || socket_path[0] == '\0') {
    g_warning("NIRI_SOCKET is not set");
    g_object_weak_ref(G_OBJECT(state->box), destroy_workspace_state, state);
    return state->box;
  }

  state->socket_fd = socket(AF_UNIX, SOCK_STREAM, 0);

  if (state->socket_fd == -1) {
    g_warning("Could not create Niri event socket: %s", strerror(errno));
    g_object_weak_ref(G_OBJECT(state->box), destroy_workspace_state, state);
    return state->box;
  }

  struct sockaddr_un address = {0};
  address.sun_family = AF_UNIX;

  if (strlen(socket_path) >= sizeof(address.sun_path)) {
    g_warning("Niri socket path is too long");
    g_object_weak_ref(G_OBJECT(state->box), destroy_workspace_state, state);
    return state->box;
  }

  g_strlcpy(address.sun_path, socket_path, sizeof(address.sun_path));

  if (connect(state->socket_fd, (struct sockaddr *)&address, sizeof(address)) ==
      -1) {
    g_warning("Could not connect to Niri event stream: %s", strerror(errno));

    close(state->socket_fd);
    state->socket_fd = -1;

    g_object_weak_ref(G_OBJECT(state->box), destroy_workspace_state, state);
    return state->box;
  }

  const char request[] = "\"EventStream\"\n";

  size_t sent = 0;

  while (sent < sizeof(request) - 1) {
    ssize_t result =
        write(state->socket_fd, request + sent, sizeof(request) - 1 - sent);

    if (result == -1 && errno == EINTR)
      continue;

    if (result <= 0) {
      g_warning("Could not request Niri event stream: %s",
                result == 0 ? "connection closed" : strerror(errno));

      close(state->socket_fd);
      state->socket_fd = -1;

      g_object_weak_ref(G_OBJECT(state->box), destroy_workspace_state, state);
      return state->box;
    }

    sent += (size_t)result;
  }

  int flags = fcntl(state->socket_fd, F_GETFL, 0);

  if (flags == -1 ||
      fcntl(state->socket_fd, F_SETFL, flags | O_NONBLOCK) == -1) {
    g_warning("Could not make Niri socket nonblocking: %s", strerror(errno));

    close(state->socket_fd);
    state->socket_fd = -1;

    g_object_weak_ref(G_OBJECT(state->box), destroy_workspace_state, state);
    return state->box;
  }

  state->source_id =
      g_unix_fd_add(state->socket_fd, G_IO_IN | G_IO_HUP | G_IO_ERR | G_IO_NVAL,
                    on_niri_socket_ready, state);

  g_object_weak_ref(G_OBJECT(state->box), destroy_workspace_state, state);

  return state->box;
}
