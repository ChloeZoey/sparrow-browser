/* The Sparrow, drawn from the same shapes as the application icon
 * (icons/hicolor/scalable/apps/io.github.ChloeZoey.SparrowBrowser.svg), in a 256x256 space with
 * the bird facing right. Used by the download window (cairo) and by Sparrow's own
 * pages (SVG). Included by sparrow.c. */

#define SP_TAIL   "M80 140 L16 190 L34 204 L104 174 Z"
#define SP_BODY   "M68 150 C66 106 104 92 128 90 C132 56 156 40 182 44 C208 48 222 70 218 96 " \
                  "C216 160 182 196 134 196 C98 196 70 180 68 150 Z"
#define SP_BREAST "M214 104 C212 162 180 194 134 194 C120 194 108 192 98 187 " \
                  "C150 182 172 150 176 114 C190 112 204 110 214 104 Z"
#define SP_CROWN  "M136 70 C144 48 164 41 184 45 C201 48 213 60 217 76 C194 62 164 62 136 70 Z"
#define SP_STRIPE "M146 80 C166 72 196 72 218 82 L216 90 C196 82 172 83 160 92 Z"
#define SP_BIB    "M214 96 C210 118 198 134 184 140 C188 124 190 112 198 100 Z"
#define SP_BEAK   "M215 78 L250 91 L216 104 Z"
#define SP_WING   "M86 128 C110 108 152 112 164 134 C150 168 108 180 52 178 C70 164 76 148 86 128 Z"
#define SP_BAR    "M96 132 C116 124 140 126 154 136"
#define SP_FEATH1 "M84 160 C106 160 128 154 146 146"
#define SP_FEATH2 "M74 172 C98 171 116 167 130 160"
#define SP_LEGS   "M118 188 L112 214 M146 188 L150 214"

/* Sparrow's own pages: the bird alone, scalable. */
static char *sparrow_svg(int size) {
    return g_strdup_printf(
        "<svg xmlns='http://www.w3.org/2000/svg' width='%d' height='%d' viewBox='0 0 256 256'>"
        "<path d='" SP_LEGS "' stroke='#7a4a2a' stroke-width='8' stroke-linecap='round' fill='none'/>"
        "<path d='" SP_TAIL "' fill='#5a3a24'/><path d='" SP_BODY "' fill='#a86b3c'/>"
        "<path d='" SP_BREAST "' fill='#f1e2cc'/><ellipse cx='184' cy='96' rx='25' ry='19' fill='#f7ecdc'/>"
        "<path d='" SP_CROWN "' fill='#6d3f20'/><path d='" SP_STRIPE "' fill='#3b2415'/>"
        "<path d='" SP_BIB "' fill='#33241b'/>"
        "<path d='" SP_BEAK "' fill='#e9a23b' stroke='#6b4413' stroke-width='3' stroke-linejoin='round'/>"
        "<circle cx='190' cy='79' r='10' fill='#14100d'/><circle cx='193' cy='76' r='3.2' fill='#fff'/>"
        "<path d='" SP_WING "' fill='#7b4a29'/>"
        "<path d='" SP_BAR "' stroke='#f3e6d2' stroke-width='9' stroke-linecap='round' fill='none'/>"
        "<path d='" SP_FEATH1 "' stroke='#3f2616' stroke-width='6' stroke-linecap='round' fill='none'/>"
        "<path d='" SP_FEATH2 "' stroke='#3f2616' stroke-width='6' stroke-linecap='round' fill='none'/></svg>",
        size, size);
}

/* A tiny reader for the paths above: absolute M, L, C and Z only. */
static void svg_path(cairo_t *cr, const char *d) {
    cairo_new_path(cr);
    char cmd = 0;
    double v[6];
    int n = 0;
    for (const char *p = d; *p;) {
        if (*p == ' ') { p++; continue; }
        if (g_ascii_isalpha(*p)) {
            cmd = *p++;
            n = 0;
            if (cmd == 'Z') cairo_close_path(cr);
            continue;
        }
        char *end;
        v[n++] = g_ascii_strtod(p, &end);
        p = end;
        if (cmd == 'M' && n == 2) { cairo_move_to(cr, v[0], v[1]); n = 0; cmd = 'L'; }
        else if (cmd == 'L' && n == 2) { cairo_line_to(cr, v[0], v[1]); n = 0; }
        else if (cmd == 'C' && n == 6) {
            cairo_curve_to(cr, v[0], v[1], v[2], v[3], v[4], v[5]);
            n = 0;
        }
    }
}

static void sp_fill(cairo_t *cr, const char *d, double r, double g, double b) {
    svg_path(cr, d);
    cairo_set_source_rgb(cr, r, g, b);
    cairo_fill(cr);
}

static void sp_line(cairo_t *cr, const char *d, double w, double r, double g, double b) {
    svg_path(cr, d);
    cairo_set_source_rgb(cr, r, g, b);
    cairo_set_line_width(cr, w);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_stroke(cr);
}

/* Centre x,y; size in pixels; flap -1..1 (wing up .. down); facing right unless
 * mirrored; tilt in radians (nose up is negative). */
static void draw_sparrow(cairo_t *cr, double x, double y, double size, double flap,
                         gboolean left, double tilt) {
    cairo_save(cr);
    cairo_translate(cr, x, y);
    if (left) cairo_scale(cr, -1, 1);
    cairo_rotate(cr, tilt);
    cairo_scale(cr, size / 256, size / 256);
    cairo_translate(cr, -128, -128);
    sp_fill(cr, SP_TAIL, .35, .23, .14);
    sp_fill(cr, SP_BODY, .66, .42, .24);
    sp_fill(cr, SP_BREAST, .95, .89, .80);
    cairo_save(cr);
    cairo_translate(cr, 184, 96);
    cairo_scale(cr, 25, 19);
    cairo_arc(cr, 0, 0, 1, 0, 2 * G_PI);
    cairo_restore(cr);
    cairo_set_source_rgb(cr, .97, .93, .86);
    cairo_fill(cr);
    sp_fill(cr, SP_CROWN, .43, .25, .13);
    sp_fill(cr, SP_STRIPE, .23, .14, .08);
    sp_fill(cr, SP_BIB, .20, .14, .11);
    svg_path(cr, SP_BEAK);
    cairo_set_source_rgb(cr, .91, .64, .23);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, .42, .27, .07);
    cairo_set_line_width(cr, 3);
    cairo_stroke(cr);
    cairo_arc(cr, 190, 79, 10, 0, 2 * G_PI);
    cairo_set_source_rgb(cr, .08, .06, .05);
    cairo_fill(cr);
    cairo_arc(cr, 193, 76, 3.2, 0, 2 * G_PI);
    cairo_set_source_rgb(cr, 1, 1, 1);
    cairo_fill(cr);
    /* the wing turns about the shoulder */
    cairo_translate(cr, 118, 135);
    cairo_rotate(cr, -flap * 0.75);
    cairo_translate(cr, -118, -135);
    sp_fill(cr, SP_WING, .48, .29, .16);
    sp_line(cr, SP_BAR, 9, .95, .90, .82);
    sp_line(cr, SP_FEATH1, 6, .25, .15, .09);
    sp_line(cr, SP_FEATH2, 6, .25, .15, .09);
    cairo_restore(cr);
}
