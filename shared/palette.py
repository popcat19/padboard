# Purpose: Compile the dark PMD foundation slots and 80×12% surface for each hue.
import math

# PMD src/ts/pmd/variables.ts and src/ts/color/oklch.ts
SLOTS = {
    "floor": (0.16, 0.022),
    "panel": (0.20, 0.032),
    "key": (0.272, 0.04016),
    "hint": (0.64, 0.111),
    "label": (0.80, 0.100),
    "active": (0.88, 0.056),
    "focus": (1.0, 0.0),
}


def linear(lightness, chroma, angle):
    a = chroma * math.cos(angle)
    b = chroma * math.sin(angle)
    red = (lightness + 0.3963377774 * a + 0.2158037573 * b) ** 3
    green = (lightness - 0.1055613458 * a - 0.0638541728 * b) ** 3
    blue = (lightness - 0.0894841775 * a - 1.291485548 * b) ** 3
    return (
        4.0767416621 * red - 3.3077115913 * green + 0.2309699292 * blue,
        -1.2684380046 * red + 2.6097574011 * green - 0.3413193965 * blue,
        -0.0041960863 * red - 0.7034186147 * green + 1.707614701 * blue,
    )


def channel(value):
    gamma = 12.92 * value if value <= 0.0031308 else 1.055 * value ** (1 / 2.4) - 0.055
    return min(255, max(0, int(gamma * 255 + 0.5)))


def rgb(lightness, chroma, hue):
    angle = math.radians(hue)
    low, high = 0.0, 0.4
    for _ in range(24):
        mid = (low + high) / 2
        if all(-1e-9 <= v <= 1 + 1e-9 for v in linear(lightness, mid, angle)):
            low = mid
        else:
            high = mid
    values = linear(lightness, min(low, chroma), angle)
    return "".join(f"{channel(v):02X}" for v in values)


def palette(hue):
    return [rgb(*slot, hue) for slot in SLOTS.values()]
