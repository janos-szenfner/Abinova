/* Abinova
 * Copyright (C) 2011-2016 Hubert Figuiere
 * Copyright (C) 2025-2026 Abinova contributors
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA
 * 02110-1301 USA.
 */


#include <gtk/gtk.h>
#ifdef GDK_WINDOWING_X11
#include <gdk/x11/gdkx.h>
#endif

#include "ut_image.h"

#include "xap_GtkUtils.h"

void XAP_gtk_window_raise(GtkWidget* w)
{
  GtkNative *native = gtk_widget_get_native(w);
  if (native && GTK_IS_WINDOW(native))
    gtk_window_present(GTK_WINDOW(native));
}

gchar* xap_gtk_file_chooser_get_filename(GtkFileChooser* chooser)
{
  GFile *file = gtk_file_chooser_get_file(chooser);
  if (!file)
    return nullptr;
  gchar *path = g_file_get_path(file);
  g_object_unref(file);
  return path;
}

gchar* xap_gtk_file_chooser_get_uri(GtkFileChooser* chooser)
{
  GFile *file = gtk_file_chooser_get_file(chooser);
  if (!file)
    return nullptr;
  gchar *uri = g_file_get_uri(file);
  g_object_unref(file);
  return uri;
}

void xap_gtk_container_add(GtkWidget* container, GtkWidget* child)
{
  if (GTK_IS_SCROLLED_WINDOW(container))
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(container), child);
  else if (GTK_IS_WINDOW(container))
    gtk_window_set_child(GTK_WINDOW(container), child);
  else if (GTK_IS_FRAME(container))
    gtk_frame_set_child(GTK_FRAME(container), child);
  else if (GTK_IS_BOX(container))
    gtk_box_append(GTK_BOX(container), child);
  else if (GTK_IS_POPOVER(container))
    gtk_popover_set_child(GTK_POPOVER(container), child);
  else if (GTK_IS_NOTEBOOK(container))
    gtk_notebook_append_page(GTK_NOTEBOOK(container), child, nullptr);
  else if (GTK_IS_GRID(container))
    gtk_grid_attach(GTK_GRID(container), child, 0, 0, 1, 1);
  else if (GTK_IS_EXPANDER(container))
    gtk_expander_set_child(GTK_EXPANDER(container), child);
  else if (GTK_IS_OVERLAY(container))
    gtk_overlay_set_child(GTK_OVERLAY(container), child);
  else
    gtk_widget_set_parent(child, container);
}

void xap_gtk_container_remove(GtkWidget* /*container*/, GtkWidget* child)
{
  gtk_widget_unparent(child);
}

void XAP_gtk_widget_set_margin(GtkWidget* w, gint margin)
{
  gtk_widget_set_margin_bottom(w, margin);
  gtk_widget_set_margin_top(w, margin);
  gtk_widget_set_margin_start(w, margin);
  gtk_widget_set_margin_end(w, margin);
}


static void s_popover_root_active_cb(GObject * root, GParamSpec *,
                                     gpointer data)
{
  if (!gtk_window_is_active(GTK_WINDOW(root)))
    gtk_popover_popdown(GTK_POPOVER(data));
}

static gboolean s_popover_event_cb(GtkEventControllerLegacy * ctl,
                                   GdkEvent * ev, gpointer data)
{
  if (gdk_event_get_event_type(ev) != GDK_BUTTON_PRESS)
    return FALSE;
  GtkWidget * pop = GTK_WIDGET(data);
  /* presses inside the popover itself also travel up the widget tree
   * (popover -> menubutton -> toplevel): skip them by surface so the
   * popover's own rows can handle their click before we pop down */
  if (gdk_event_get_surface(ev) ==
      gtk_native_get_surface(GTK_NATIVE(pop)))
    return FALSE;
  /* the popover lives on its own surface under XWayland, so any
   * press reaching the toplevel is by definition outside it; let the
   * popover's own toggle button handle its press itself, though */
  GtkWidget * parent = gtk_widget_get_parent(pop);
  double x, y;
  if (parent && gdk_event_get_position(ev, &x, &y))
  {
    graphene_point_t pt;
    graphene_point_t from;
    graphene_point_init(&from, static_cast<float>(x),
                        static_cast<float>(y));
    if (gtk_widget_compute_point(
          gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(ctl)),
          parent, &from, &pt) &&
        pt.x >= 0 && pt.y >= 0 &&
        pt.x <= static_cast<float>(gtk_widget_get_width(parent)) &&
        pt.y <= static_cast<float>(gtk_widget_get_height(parent)))
      return FALSE;
  }
  gtk_popover_popdown(GTK_POPOVER(pop));
  return FALSE;
}

static void s_popover_unmap_cb(GtkWidget * pop, gpointer)
{
  GtkEventController * ctl = GTK_EVENT_CONTROLLER(
    g_object_get_data(G_OBJECT(pop), "xap-click-ctl"));
  GtkRoot * root = gtk_widget_get_root(pop);
  if (ctl && GTK_IS_WIDGET(root))
    gtk_widget_remove_controller(GTK_WIDGET(root), ctl);
  g_object_set_data(G_OBJECT(pop), "xap-click-ctl", nullptr);
}

static gboolean s_popover_raise_idle(gpointer data)
{
#ifdef GDK_WINDOWING_X11
  GtkWidget * pop = GTK_WIDGET(data);
  if (!gtk_widget_get_mapped(pop))
    return G_SOURCE_REMOVE;
  if (GdkSurface * surf = gtk_native_get_surface(GTK_NATIVE(pop)))
    {
      if (GDK_IS_X11_SURFACE(surf))
        XRaiseWindow(xap_gdk_x11_display_get_xdisplay(
                         gdk_surface_get_display(surf)),
                     xap_gdk_x11_surface_get_xid(surf));
    }
#endif
  /* one shot is enough under a compositor; a continuous restack
   * flood keeps cancelling the surface's pending frame and the
   * popover stays invisible under Mutter */
  return G_SOURCE_REMOVE;
}

static gboolean s_popover_add_click_ctl_idle(gpointer data)
{
  GtkWidget * pop = GTK_WIDGET(data);
  if (g_object_get_data(G_OBJECT(pop), "xap-click-ctl") ||
      !gtk_widget_get_mapped(pop))
    return G_SOURCE_REMOVE;
  GtkRoot * root = gtk_widget_get_root(pop);
  if (!GTK_IS_WIDGET(root))
    return G_SOURCE_REMOVE;
  /* the seat-grab autohide relies on does not work under rootless
   * XWayland (outside presses are swallowed without dismissing), so
   * dismiss on any press that reaches the toplevel while the popover
   * is mapped */
  /* a legacy controller observes the raw events without claiming
   * them, so presses still reach their real targets (the popover's
   * toggle button, other buttons, the document) while we pop down */
  GtkEventController * ctl = gtk_event_controller_legacy_new();
  gtk_event_controller_set_propagation_phase(ctl, GTK_PHASE_CAPTURE);
  g_signal_connect(ctl, "event",
                   G_CALLBACK(s_popover_event_cb), pop);
  gtk_widget_add_controller(GTK_WIDGET(root), ctl);
  g_object_set_data(G_OBJECT(pop), "xap-click-ctl", ctl);
  return G_SOURCE_REMOVE;
}

static void s_popover_map_cb(GtkWidget * pop, gpointer)
{
  /* on bare X servers (no compositor/WM, e.g. Xephyr) the popover
   * surface can stay stacked below the toplevel it belongs to:
   * it renders nowhere and outside presses land on the document.
   * Raise it on idle, after GDK finished its own configure/lower,
   * so it stays visible and receives pointer input. */
  g_timeout_add_full(G_PRIORITY_DEFAULT, 120,
                     s_popover_raise_idle,
                     g_object_ref(pop),
                     reinterpret_cast<GDestroyNotify>(g_object_unref));
  GtkRoot * root = gtk_widget_get_root(pop);
  if (!GTK_IS_WIDGET(root))
    return;
  /* once the popover is attached to a window, watch that window's
   * activation: when the user switches to another application the
   * popover must go away instead of hovering above the other app */
  g_signal_connect_object(root, "notify::is-active",
                          G_CALLBACK(s_popover_root_active_cb),
                          pop, static_cast<GConnectFlags>(0));
  /* install the outside-press watcher on idle: the press that opened
   * the popover is still being dispatched right now, and a controller
   * added mid-sequence sees a phantom (0,0) press */
  g_idle_add_full(G_PRIORITY_DEFAULT_IDLE,
                  s_popover_add_click_ctl_idle,
                  g_object_ref(pop),
                  reinterpret_cast<GDestroyNotify>(g_object_unref));
}

void XAP_gtk_a11y_name(GtkWidget* w, const char* name)
{
  if (!w || !name || !*name)
    return;
  gtk_accessible_update_property(GTK_ACCESSIBLE(w),
                                 GTK_ACCESSIBLE_PROPERTY_LABEL,
                                 name, -1);
}

/* TRUE when the widget's subtree contains a GtkLabel with real text —
 * GTK derives the accessible name of a button from its label child,
 * so such a control is already named and must not be overridden. */
static gboolean s_has_text_label(GtkWidget* w)
{
  if (GTK_IS_LABEL(w))
    {
      const gchar * t = gtk_label_get_text(GTK_LABEL(w));
      if (t && *t)
        return TRUE;
    }
  for (GtkWidget * c = gtk_widget_get_first_child(w); c;
       c = gtk_widget_get_next_sibling(c))
    {
      if (s_has_text_label(c))
        return TRUE;
    }
  return FALSE;
}

/* TRUE when the control already has a visible text label of its own
 * (button/menu-button label property or a label descendant). */
static gboolean s_has_own_label(GtkWidget* w)
{
  if (GTK_IS_MENU_BUTTON(w))
    {
      const gchar * l = gtk_menu_button_get_label(GTK_MENU_BUTTON(w));
      if (l && *l)
        return TRUE;
    }
  if (GTK_IS_BUTTON(w))
    {
      const gchar * l = gtk_button_get_label(GTK_BUTTON(w));
      if (l && *l)
        return TRUE;
    }
  if (GTK_IS_CHECK_BUTTON(w))
    {
      const gchar * l = gtk_check_button_get_label(GTK_CHECK_BUTTON(w));
      if (l && *l)
        return TRUE;
    }
  return s_has_text_label(w);
}

/* widgets that announce themselves with a visible label: name them
 * from the tooltip only when they carry no text label. */
static gboolean s_is_labelled_control(GtkWidget* w)
{
  return GTK_IS_BUTTON(w) || GTK_IS_MENU_BUTTON(w) ||
    GTK_IS_CHECK_BUTTON(w);
}

/* widgets that never carry a visible label of their own: the tooltip
 * is the only name source, so use it unconditionally. */
static gboolean s_is_unlabelled_control(GtkWidget* w)
{
  return GTK_IS_DROP_DOWN(w) || GTK_IS_SPIN_BUTTON(w) ||
    GTK_IS_EDITABLE(w) || GTK_IS_TEXT_VIEW(w) ||
    GTK_IS_RANGE(w) || GTK_IS_SWITCH(w);
}

void XAP_gtk_a11y_name_from_tooltip(GtkWidget* w)
{
  if (!w)
    return;
  const gchar * tip = gtk_widget_get_tooltip_text(w);
  if (!tip || !*tip)
    return;
  if ((s_is_labelled_control(w) && !s_has_own_label(w)) ||
      s_is_unlabelled_control(w))
    gtk_accessible_update_property(GTK_ACCESSIBLE(w),
                                   GTK_ACCESSIBLE_PROPERTY_LABEL,
                                   tip, -1);
}

void XAP_gtk_a11y_auto_name(GtkWidget* root)
{
  if (!root)
    return;
  XAP_gtk_a11y_name_from_tooltip(root);
  for (GtkWidget * c = gtk_widget_get_first_child(root); c;
       c = gtk_widget_get_next_sibling(c))
    XAP_gtk_a11y_auto_name(c);
}

void XAP_gtk_a11y_name_descendants(GtkWidget* root, const char* name)
{
  if (!root || !name || !*name)
    return;
  for (GtkWidget * c = gtk_widget_get_first_child(root); c;
       c = gtk_widget_get_next_sibling(c))
    {
      if ((s_is_labelled_control(c) && !s_has_own_label(c)) ||
          s_is_unlabelled_control(c))
        gtk_accessible_update_property(GTK_ACCESSIBLE(c),
                                       GTK_ACCESSIBLE_PROPERTY_LABEL,
                                       name, -1);
      XAP_gtk_a11y_name_descendants(c, name);
    }
}

static void s_popover_a11y_cb(GtkWidget * pop, gpointer)
{
  /* popover children are attached lazily and live on their own
   * surface — name them when the popover first maps */
  XAP_gtk_a11y_auto_name(pop);
}

static void s_pixbuf_cap_prepared_size(GdkPixbufLoader* ldr,
                                       gint width, gint height,
                                       gpointer /*user_data*/)
{
  if (width <= 0 || height <= 0)
    return;
  if (!UT_image_size_exceeds_limits(width, height))
    return;
  UT_sint32 cw = width, ch = height;
  UT_image_size_clamp(cw, ch);
  gdk_pixbuf_loader_set_size(ldr, cw, ch);
}

GdkPixbufLoader* xap_gtk_pixbuf_loader_new_capped(void)
{
  GdkPixbufLoader * ldr = gdk_pixbuf_loader_new();
  if (!ldr)
    return nullptr;
  g_signal_connect(ldr, "size-prepared",
                   G_CALLBACK(s_pixbuf_cap_prepared_size), nullptr);
  return ldr;
}

GdkPixbuf* xap_gtk_pixbuf_enforce_limits(GdkPixbuf* pixbuf)
{
  if (!pixbuf)
    return nullptr;
  UT_sint32 w = gdk_pixbuf_get_width(pixbuf);
  UT_sint32 h = gdk_pixbuf_get_height(pixbuf);
  if (!UT_image_size_exceeds_limits(w, h))
    return pixbuf;
  UT_image_size_clamp(w, h);
  GdkPixbuf * scaled = gdk_pixbuf_scale_simple(pixbuf, w, h,
                                               GDK_INTERP_BILINEAR);
  g_object_unref(G_OBJECT(pixbuf));
  return scaled;
}

GtkWidget* xap_gtk_popover_new(void)
{
  GtkWidget * pop = gtk_popover_new();
  /* no grab: under rootless XWayland the autohide grab swallows all
   * outside presses without ever dismissing the popover */
  gtk_popover_set_autohide(GTK_POPOVER(pop), FALSE);
  g_signal_connect(pop, "map", G_CALLBACK(s_popover_map_cb), nullptr);
  g_signal_connect(pop, "unmap", G_CALLBACK(s_popover_unmap_cb), nullptr);
  g_signal_connect(pop, "map", G_CALLBACK(s_popover_a11y_cb), nullptr);
  return pop;
}

GdkTexture* xap_gdk_texture_new_from_pixbuf(GdkPixbuf* pixbuf)
{
  /* what gdk_texture_new_for_pixbuf() did: wrap the pixbuf's own
   * pixel store in a memory texture — no copy, the GBytes holds a
   * pixbuf reference so the store outlives the texture */
  g_return_val_if_fail(GDK_IS_PIXBUF(pixbuf), nullptr);
  GBytes * bytes = g_bytes_new_with_free_func(
      gdk_pixbuf_read_pixels(pixbuf),
      gdk_pixbuf_get_height(pixbuf) * (gsize)gdk_pixbuf_get_rowstride(pixbuf),
      (GDestroyNotify)g_object_unref, g_object_ref(pixbuf));
  GdkTexture * texture = gdk_memory_texture_new(
      gdk_pixbuf_get_width(pixbuf), gdk_pixbuf_get_height(pixbuf),
      gdk_pixbuf_get_has_alpha(pixbuf) ? GDK_MEMORY_R8G8B8A8
                                       : GDK_MEMORY_R8G8B8,
      bytes, gdk_pixbuf_get_rowstride(pixbuf));
  g_bytes_unref(bytes);
  return texture;
}

void xap_gdk_cairo_set_source_pixbuf(cairo_t* cr, const GdkPixbuf* pixbuf,
                                     double x, double y)
{
  /* gdk_cairo_set_source_pixbuf() replacement per GTK's own
   * suggestion: texture download -> cairo_set_source_surface */
  GdkTexture * texture =
      xap_gdk_texture_new_from_pixbuf(const_cast<GdkPixbuf*>(pixbuf));  // NOSONAR cpp:S859 — texture creation only reads the pixbuf
  if (!texture)
    return;
  GdkTextureDownloader * dl = gdk_texture_downloader_new(texture);
  /* premultiplied BGRA is cairo's ARGB32 in memory order */
  gdk_texture_downloader_set_format(dl, GDK_MEMORY_B8G8R8A8_PREMULTIPLIED);
  gsize stride = 0;
  GBytes * bytes = gdk_texture_downloader_download_bytes(dl, &stride);
  gdk_texture_downloader_free(dl);
  g_object_unref(texture);
  if (!bytes)
    return;
  cairo_surface_t * surface = cairo_image_surface_create_for_data(
      const_cast<guchar*>(static_cast<const guchar*>(  // NOSONAR cpp:S859 — surface is only ever used as a cairo source — data is read, never written
          g_bytes_get_data(bytes, nullptr))),
      CAIRO_FORMAT_ARGB32,
      gdk_pixbuf_get_width(pixbuf), gdk_pixbuf_get_height(pixbuf),
      static_cast<int>(stride));
  /* the surface reads the downloaded bytes — keep them alive until
   * the surface is destroyed */
  static cairo_user_data_key_t s_bytes_key;
  cairo_surface_set_user_data(surface, &s_bytes_key, bytes,
                              (cairo_destroy_func_t)g_bytes_unref);
  cairo_set_source_surface(cr, surface, x, y);
  cairo_surface_destroy(surface);
}

GdkPixbuf* xap_gdk_pixbuf_get_from_surface(cairo_surface_t* surface,
                                           int x, int y, int w, int h)
{
  /* gdk_pixbuf_get_from_surface() replacement: flatten the region
   * into an ARGB32 image surface, then undo cairo's premultiplied
   * BGRA into the pixbuf's straight RGBA */
  cairo_surface_t * img =
      cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
  cairo_t * cr = cairo_create(img);
  cairo_set_source_surface(cr, surface, -x, -y);
  cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
  cairo_paint(cr);
  cairo_destroy(cr);
  if (cairo_surface_status(img) != CAIRO_STATUS_SUCCESS)
    {
      cairo_surface_destroy(img);
      return nullptr;
    }
  GdkPixbuf * pixbuf = gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, w, h);
  if (!pixbuf)
    {
      cairo_surface_destroy(img);
      return nullptr;
    }
  const guchar * src = cairo_image_surface_get_data(img);
  const int src_stride = cairo_image_surface_get_stride(img);
  guchar * dst = gdk_pixbuf_get_pixels(pixbuf);
  const int dst_stride = gdk_pixbuf_get_rowstride(pixbuf);
  for (int j = 0; j < h; ++j)
    {
      const guint32 * srow =
          reinterpret_cast<const guint32*>(src + j * src_stride);
      guchar * drow = dst + j * dst_stride;
      for (int i = 0; i < w; ++i)
        {
          const guint32 p = srow[i];
          const guint a = p >> 24;
          guint r = (p >> 16) & 0xff, g = (p >> 8) & 0xff, b = p & 0xff;
          if (a != 0 && a != 255)
            {
              r = (r * 255 + a / 2) / a;
              g = (g * 255 + a / 2) / a;
              b = (b * 255 + a / 2) / a;
            }
          drow[4*i+0] = static_cast<guchar>(r); drow[4*i+1] = static_cast<guchar>(g);
          drow[4*i+2] = static_cast<guchar>(b); drow[4*i+3] = static_cast<guchar>(a);
        }
    }
  cairo_surface_destroy(img);
  return pixbuf;
}

#ifdef GDK_WINDOWING_X11
Display* xap_gdk_x11_display_get_xdisplay(GdkDisplay* display)
{
  G_GNUC_BEGIN_IGNORE_DEPRECATIONS
  return gdk_x11_display_get_xdisplay(display);
  G_GNUC_END_IGNORE_DEPRECATIONS
}

Window xap_gdk_x11_surface_get_xid(GdkSurface* surface)
{
  G_GNUC_BEGIN_IGNORE_DEPRECATIONS
  return gdk_x11_surface_get_xid(surface);
  G_GNUC_END_IGNORE_DEPRECATIONS
}

Atom xap_gdk_x11_get_xatom_by_name_for_display(GdkDisplay* display,
                                             const char* name)
{
  G_GNUC_BEGIN_IGNORE_DEPRECATIONS
  return gdk_x11_get_xatom_by_name_for_display(display, name);
  G_GNUC_END_IGNORE_DEPRECATIONS
}

void xap_gdk_x11_monitor_get_workarea(GdkMonitor* monitor,
                                      GdkRectangle* workarea)
{
  G_GNUC_BEGIN_IGNORE_DEPRECATIONS
  gdk_x11_monitor_get_workarea(monitor, workarea);
  G_GNUC_END_IGNORE_DEPRECATIONS
}
#endif
