// Purpose: Derive a PMD hue from the Android Material You primary seed.
package wine.dawn.padboard;

final class Palette {
    private static double linear(int value) {
        double s = (value & 255) / 255.0;
        return s <= 0.04045 ? s / 12.92 : Math.pow((s + 0.055) / 1.055, 2.4);
    }

    static int hue(int argb) {
        double r = linear(argb >> 16), g = linear(argb >> 8), b = linear(argb);
        double l = Math.cbrt(0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b);
        double m = Math.cbrt(0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b);
        double s = Math.cbrt(0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b);
        double a = 1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s;
        double blue = 0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s;
        if (Math.hypot(a, blue) < 0.015) return 20;
        return ((int) Math.round(Math.toDegrees(Math.atan2(blue, a))) + 360) % 360;
    }
}
