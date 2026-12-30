/* The icons of sites, on the tabs. The page's own process fetches and draws them (icon.js);
 * this one gets their pixels and never reads a site's picture. Included by sparrow.c. */

#define ICON_SIDE 32            /* 16 pixels at scale 2 */

static const char icon_js[] =
#include "icon.js.h"
;

static void icon_came(GObject *o, GAsyncResult *r, gpointer d) {
    JSCValue *v = webkit_web_view_call_async_javascript_function_finish(WEBKIT_WEB_VIEW(o), r, NULL);
    char *host = d;             /* of the page that was asked */
    Tab *t = v && jsc_value_is_array(v) ? tab_of_view(WEBKIT_WEB_VIEW(o)) : NULL;
    char *now = t ? host_of(t->uri) : NULL;
    if (t && now && g_str_equal(now, host)) {
        JSCValue *url = jsc_value_object_get_property_at_index(v, 0);
        JSCValue *text = jsc_value_object_get_property_at_index(v, 1);
        char *code = jsc_value_to_string(text);
        gsize n = 0;
        guchar *p = strlen(code) < 8 * ICON_SIDE * ICON_SIDE ? g_base64_decode(code, &n) : NULL;
        if (n == 4 * ICON_SIDE * ICON_SIDE) {
            cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, ICON_SIDE, ICON_SIDE);
            guchar *row = cairo_image_surface_get_data(s);
            int stride = cairo_image_surface_get_stride(s);
            for (int i = 0; row && i < ICON_SIDE * ICON_SIDE; i++) {    /* cairo wants the colours times alpha */
                guint32 a = p[4 * i + 3], c = a << 24 | (p[4 * i] * a / 255) << 16 |
                            (p[4 * i + 1] * a / 255) << 8 | p[4 * i + 2] * a / 255;
                memcpy(row + i / ICON_SIDE * stride + i % ICON_SIDE * 4, &c, 4);
            }
            cairo_surface_mark_dirty(s);
            set_favicon(t, s);
            cairo_surface_destroy(s);
            t->icon_url = jsc_value_to_string(url);
        }
        g_free(p);
        g_free(code);
        g_object_unref(url);
        g_object_unref(text);
    }
    g_clear_object(&v);
    g_free(now);
    g_free(host);
}

/* After a page has loaded, and when its title changes later: some sites change both. */
static void want_icon(Tab *t) {
    if (!t->view || !favicons_wanted() || t->priv || !is_web(t->uri)) return;
    t->icon_time = g_get_monotonic_time();
    GVariantBuilder args;
    g_variant_builder_init(&args, G_VARIANT_TYPE_VARDICT);
    g_variant_builder_add(&args, "{sv}", "old", g_variant_new_string(t->icon_url ? t->icon_url : ""));
    g_variant_builder_add(&args, "{sv}", "SIDE", g_variant_new_double(ICON_SIDE));
    webkit_web_view_call_async_javascript_function(t->view, icon_js, -1, g_variant_builder_end(&args),
                                                   WORLD, NULL, NULL, icon_came, host_of(t->uri));
}
