/* testpage - print-quality test page as PostScript (A4).
 * Usage: testpage [output.ps | -]     default: /tmp/quality_test.ps */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W 595.276
#define H 841.89

static FILE *o;

/* Shortest decimal that round-trips, always with a decimal point. */
static const char *num(double v)
{
    static char ring[8][32];
    static int k;
    char *s = ring[k = (k + 1) % 8];
    for (int p = 1; p <= 17; p++) {
        snprintf(s, 32, "%.*g", p, v);
        if (strtod(s, NULL) == v && !strchr(s, 'e'))
            break;
    }
    if (!strchr(s, '.'))
        strcat(s, ".0");
    return s;
}

static void font(int pt)
{
    fprintf(o, "/Helvetica findfont %d scalefont setfont\n", pt);
}

static void text(double y, const char *s)
{
    fprintf(o, "40 %f moveto (%s) show\n", y, s);
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "/tmp/quality_test.ps";
    o = strcmp(path, "-") ? fopen(path, "w") : stdout;
    if (!o) {
        perror(path);
        return 1;
    }

    fputs("%!PS-Adobe-3.0\n", o);
    fprintf(o, "%%%%BoundingBox: 0 0 %.0f %.0f\n", W, H);
    fputs("%%Pages: 1\n", o);
    fputs("/Helvetica-Bold findfont 20 scalefont setfont\n", o);
    text(H - 60, "Canon G1010 - Print Quality Test");
    font(9);
    text(H - 76, "queue: ______________   date: __________");

    /* fine text ladder */
    font(10);
    text(H - 100, "Fine text ladder");
    double y = H - 118;
    for (int pt = 4; pt <= 11; pt++) {
        font(pt);
        fprintf(o, "40 %f moveto (%dpt The quick brown fox jumps over the lazy dog "
                   "1234567 8/8/26) show\n", y, pt);
        y -= pt + 5.5;
    }

    /* hairlines */
    font(9);
    text(H - 250, "Hairlines 0.10pt -> 1.00pt  - banding / dot placement");
    static const double widths[] = { 0.1, 0.15, 0.2, 0.25, 0.3, 0.4, 0.5, 0.6, 0.8, 1.0 };
    double yy = H - 264;
    for (int i = 0; i < 10; i++) {
        fprintf(o, "%s setlinewidth 40 %s moveto %s %s lineto stroke\n",
                num(widths[i]), num(yy), num(W - 40), num(yy));
        fprintf(o, "/Helvetica findfont 6 scalefont setfont 4 %s moveto (%s) show\n",
                num(yy - 2), num(widths[i]));
        yy -= 11;
    }

    /* greyscale ramp */
    font(9);
    text(H - 385, "Greyscale ramp 0-100% - 21 steps");
    for (int i = 0; i < 21; i++) {
        double x = 24.5 * (i + 1);
        fprintf(o, "%.4f setgray 40 %s moveto %.2f %s lineto %.2f %s lineto 40 %s lineto closepath fill\n",
                i / 20.0, num(H - 420), x, num(H - 420), x, num(H - 455), num(H - 455));
        fprintf(o, "40 %f moveto\n", H - 420);
    }

    /* colour ramps */
    fputs("0 setgray /Helvetica findfont 9 scalefont setfont\n", o);
    text(H - 478, "CMY ramps - colour mixing");
    for (int row = 0; row < 3; row++) {
        double base = H - 515 - row * 34;
        for (int i = 0; i < 21; i++) {
            double t = i / 20.0, x = 24.5 * (i + 1);
            double c = row == 0 ? 1 - t : t;
            double m = row == 1 ? 1 - t : t;
            double ye = row == 2 ? 1 - t : t;
            fprintf(o, "%.4f %.4f %.4f setrgbcolor 40 %s moveto %.2f %s lineto %.2f %s lineto "
                       "40 %s lineto closepath fill\n",
                    c, m, ye, num(base), x, num(base), x, num(base - 28), num(base - 28));
        }
        fprintf(o, "0 setgray /Helvetica-Bold findfont 8 scalefont setfont %s %s moveto (%c) show\n",
                num(W - 52), num(base - 18), "CMY"[row]);
    }

    /* solid patches */
    fputs("0 setgray /Helvetica findfont 9 scalefont setfont\n", o);
    text(H - 620, "Solid patches - ink density");
    static const struct { const char *c, *m, *y; double sum; const char *label; } p[] = {
        { "0", "0", "0", 0, "K" },       { "1", "0", "0", 1, "C" },
        { "0", "1", "0", 1, "M" },       { "0", "0", "1", 1, "Y" },
        { "0.5", "0", "0", 0.5, "50C" }, { "0", "0.5", "0", 0.5, "50M" },
        { "0", "0", "0.5", 0.5, "50Y" }, { "0.5", "0.5", "0.5", 1.5, "50K" },
    };
    for (int i = 0; i < 8; i++) {
        int x0 = 40 + i * 62;
        fprintf(o, "%s %s %s setrgbcolor %d %s moveto %d %s lineto %d %s lineto %d %s lineto "
                   "closepath fill\n",
                p[i].c, p[i].m, p[i].y, x0, num(H - 680), x0 + 58, num(H - 680),
                x0 + 58, num(H - 640), x0, num(H - 640));
        fputs(p[i].sum < 1.2 ? "1 1 1 setrgbcolor\n" : "0 0 0 setrgbcolor\n", o);
        fprintf(o, "/Helvetica-Bold findfont 10 scalefont setfont %d %s moveto (%s) show\n",
                x0 + 29, num(H - 664), p[i].label);
    }
    fputs("0 setgray\n", o);

    /* fine grid 0.5 mm */
    font(9);
    text(H - 705, "Fine grid 0.5mm - alignment / linearity");
    double step = 0.5 / 25.4 * 72;
    fputs("0.25 setlinewidth\n", o);
    for (double x = 40.0; x < W - 40; x += step)
        fprintf(o, "%.2f %s moveto %.2f %s lineto stroke\n", x, num(H - 724), x, num(H - 764));
    for (double gy = H - 724; gy > H - 764; gy -= step)
        fprintf(o, "40 %.2f moveto %s %.2f lineto stroke\n", gy, num(W - 40), gy);
    font(8);
    fputs("40 40 moveto (G1010 open-driver test page - A4 - 600dpi) show\n", o);
    fputs("showpage\n", o);

    if (fflush(o) || (o != stdout && fclose(o))) {
        perror(path);
        return 1;
    }
    if (o != stdout)
        printf("wrote %s\n", path);
    return 0;
}
