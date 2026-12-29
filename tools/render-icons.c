/* Renders the SVG icon to the PNG sizes kept in icons/. Only needed after the
 * drawing changes: cc render-icons.c $(pkg-config --cflags --libs gdk-pixbuf-2.0)
 * then run it from the project folder. */
#include <gdk-pixbuf/gdk-pixbuf.h>

int main(void) {
    const int sizes[] = { 16, 22, 24, 32, 48, 64, 128, 256 };
    for (unsigned i = 0; i < G_N_ELEMENTS(sizes); i++) {
        GError *e = NULL;
        GdkPixbuf *p = gdk_pixbuf_new_from_file_at_size(
            "icons/hicolor/scalable/apps/io.github.ChloeZoey.SparrowBrowser.svg", sizes[i], sizes[i], &e);
        char *dir = g_strdup_printf("icons/hicolor/%dx%d/apps", sizes[i], sizes[i]);
        char *out = g_strdup_printf("%s/io.github.ChloeZoey.SparrowBrowser.png", dir);
        g_mkdir_with_parents(dir, 0755);
        if (!p || !gdk_pixbuf_save(p, out, "png", &e, NULL)) {
            g_printerr("%s\n", e ? e->message : "failed");
            return 1;
        }
        g_object_unref(p);
        g_free(out);
        g_free(dir);
    }
    return 0;
}
