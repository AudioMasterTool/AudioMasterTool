#!/usr/bin/env python3
"""Genera el icono de AudioMasterTool (el engranaje de latón con su piloto, el mismo emblema de la barra lateral).

Uso: python packaging/icono/generar-icono.py
Necesita: pip install cairocffi pillow

Escribe en packaging/icono/:
  AudioMasterTool.ico       icono de Windows (16, 20, 24, 32, 40, 48, 64, 96, 128 y 256 px)
  icono-512.png             icono grande del ejecutable (JUCE: ICON_BIG; 48 y 256 px) y de la documentación
  icono-32.png              icono pequeño del ejecutable (JUCE: ICON_SMALL; 16 y 32 px, solo el engranaje)
  icono-256.png             para la documentación
  asistente-grande.bmp, asistente-pequeno.bmp   imágenes del asistente del instalador (Inno Setup)

Los colores y la forma del engranaje son los del programa (src/ui/AmtLookAndFeel.h y ui::makeGearPath).
Los tamaños pequeños (≤ 32 px) dibujan solo el engranaje, más grande y sin placa, para que se reconozca.
"""
import io
import math
import os

import cairocffi as cairo
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
FONTS = os.path.join(HERE, "..", "..", "resources", "fonts")


def rgb(hex_value, alpha=1.0):
    return ((hex_value >> 16 & 255) / 255.0, (hex_value >> 8 & 255) / 255.0, (hex_value & 255) / 255.0, alpha)


# Paleta del programa (AmtLookAndFeel.h)
BACKGROUND = 0x15120F
BACKGROUND_HI = 0x1D1915
PANEL = 0x221C17
PANEL_RAISED = 0x2E261F
RECESS = 0x0E0C0A
OUTLINE = 0x3D3228
BRASS = 0xC9A24B
BRASS_LIGHT = 0xECD08A
BRASS_DARK = 0x7A5A22
AMBER = 0xFFB54A
AMBER_DEEP = 0xFF8A1F


def gear_path(ctx, cx, cy, outer, teeth, tooth_depth, hole):
    """ui::makeGearPath: dientes trapezoidales y agujero central (regla par-impar)."""
    root = outer * (1.0 - tooth_depth)
    step = 2.0 * math.pi / teeth
    first = True
    for i in range(teeth):
        a0 = i * step
        for r, a in ((root, a0), (outer, a0 + step * 0.12), (outer, a0 + step * 0.40), (root, a0 + step * 0.52)):
            x, y = cx + r * math.sin(a), cy - r * math.cos(a)
            if first:
                ctx.move_to(x, y)
                first = False
            else:
                ctx.line_to(x, y)
    ctx.close_path()
    if hole > 0:
        h = outer * hole
        ctx.new_sub_path()
        ctx.arc(cx, cy, h, 0, 2 * math.pi)
        ctx.close_path()


def brass_gradient(y0, y1):
    """ui::brassGradient: claro arriba, latón a media altura y oscuro abajo."""
    grad = cairo.LinearGradient(0, y0, 0, y1)
    grad.add_color_stop_rgba(0.0, *rgb(BRASS_LIGHT))
    grad.add_color_stop_rgba(0.45, *rgb(BRASS))
    grad.add_color_stop_rgba(1.0, *rgb(BRASS_DARK))
    return grad


def rounded_rect(ctx, x, y, w, h, r):
    ctx.new_sub_path()
    ctx.arc(x + w - r, y + r, r, -math.pi / 2, 0)
    ctx.arc(x + w - r, y + h - r, r, 0, math.pi / 2)
    ctx.arc(x + r, y + h - r, r, math.pi / 2, math.pi)
    ctx.arc(x + r, y + r, r, math.pi, 3 * math.pi / 2)
    ctx.close_path()


def surface_to_image(surface):
    buf = io.BytesIO()
    surface.write_to_png(buf)
    buf.seek(0)
    return Image.open(buf).convert("RGBA")


def glow_layer(size, draw, colour_hex, alpha, blur):
    """Resplandor: la forma rellena de color, desenfocada (como juce::DropShadow)."""
    surface = cairo.ImageSurface(cairo.FORMAT_ARGB32, size, size)
    ctx = cairo.Context(surface)
    ctx.set_fill_rule(cairo.FILL_RULE_EVEN_ODD)
    draw(ctx)
    ctx.set_source_rgba(*rgb(colour_hex, alpha))
    ctx.fill()
    return surface_to_image(surface).filter(ImageFilter.GaussianBlur(blur))


def draw_rivet(ctx, cx, cy, r):
    ctx.arc(cx, cy + r * 0.25, r * 1.15, 0, 2 * math.pi)
    ctx.set_source_rgba(0, 0, 0, 0.45)
    ctx.fill()
    grad = cairo.RadialGradient(cx - r * 0.4, cy - r * 0.5, 0, cx - r * 0.4, cy - r * 0.5, r * 2.0)
    grad.add_color_stop_rgba(0, *rgb(BRASS_LIGHT))
    grad.add_color_stop_rgba(1, *rgb(0x4F3A16))
    ctx.arc(cx, cy, r, 0, 2 * math.pi)
    ctx.set_source(grad)
    ctx.fill()


def draw_lamp(ctx, cx, cy, radius, scale):
    """ui::drawLamp encendido: aro de latón, cristal ámbar y brillo especular."""
    bezel = max(radius * 0.18, 0.9 * scale)
    # Aro
    ctx.arc(cx, cy, radius, 0, 2 * math.pi)
    ctx.set_source(brass_gradient(cy - radius, cy + radius))
    ctx.fill()
    ctx.arc(cx, cy, radius - bezel, 0, 2 * math.pi)
    ctx.set_source_rgba(0, 0, 0, 0.5)
    ctx.set_line_width(max(0.6, radius * 0.05))
    ctx.stroke()
    # Cristal
    glass = radius - bezel
    grad = cairo.RadialGradient(cx, cy - glass * 0.1, 0, cx, cy - glass * 0.1, glass * 1.15)
    grad.add_color_stop_rgba(0.0, *rgb(0xFFE7B8))
    grad.add_color_stop_rgba(0.45, *rgb(AMBER))
    grad.add_color_stop_rgba(1.0, *rgb(0x8A3E06))
    ctx.arc(cx, cy, glass, 0, 2 * math.pi)
    ctx.set_source(grad)
    ctx.fill()
    # Brillo
    ctx.save()
    ctx.translate(cx - glass * 0.12, cy - glass * 0.24)
    ctx.scale(glass * 0.45, glass * 0.25)
    ctx.arc(0, 0, 1, 0, 2 * math.pi)
    ctx.restore()
    ctx.set_source_rgba(1, 1, 1, 0.30)
    ctx.fill()


def render(size):
    """Icono a 'size' px, dibujado a 4x y reducido (bordes más limpios en tamaños pequeños)."""
    s = size * 4
    small = size <= 32
    surface = cairo.ImageSurface(cairo.FORMAT_ARGB32, s, s)
    ctx = cairo.Context(surface)
    ctx.set_fill_rule(cairo.FILL_RULE_EVEN_ODD)
    c = s / 2.0
    layers = []

    if not small:
        # Placa: el mismo marco de latón con remaches que las tarjetas del programa
        m = s * 0.03
        r = s * 0.2
        shadow = glow_layer(s, lambda x: rounded_rect(x, m, m + s * 0.012, s - 2 * m, s - 2 * m, r), 0x000000, 0.6, s * 0.02)
        layers.append(shadow)
        rounded_rect(ctx, m, m, s - 2 * m, s - 2 * m, r)
        ctx.set_source(brass_gradient(m, s - m))
        ctx.fill()
        b = s * 0.035
        inner = cairo.RadialGradient(c, c * 0.85, 0, c, c, s * 0.62)
        inner.add_color_stop_rgba(0, *rgb(PANEL_RAISED))
        inner.add_color_stop_rgba(0.55, *rgb(PANEL))
        inner.add_color_stop_rgba(1, *rgb(RECESS))
        rounded_rect(ctx, m + b, m + b, s - 2 * (m + b), s - 2 * (m + b), r - b)
        ctx.set_source(inner)
        ctx.fill()
        rounded_rect(ctx, m + b, m + b, s - 2 * (m + b), s - 2 * (m + b), r - b)
        ctx.set_source_rgba(0, 0, 0, 0.55)
        ctx.set_line_width(s * 0.006)
        ctx.stroke()
        rr = s * 0.022
        inset = m + b + s * 0.07
        for x, y in ((inset, inset), (s - inset, inset), (inset, s - inset), (s - inset, s - inset)):
            draw_rivet(ctx, x, y, rr)
        outer = s * 0.33
    else:
        outer = s * 0.48

    plate = surface_to_image(surface)

    gear = cairo.ImageSurface(cairo.FORMAT_ARGB32, s, s)
    g = cairo.Context(gear)
    g.set_fill_rule(cairo.FILL_RULE_EVEN_ODD)
    gear_path(g, c, c, outer, 10, 0.2, 0.42)
    g.set_source(brass_gradient(c - outer, c + outer))
    g.fill_preserve()
    g.set_source_rgba(*rgb(0x3A2A0E, 0.9))
    g.set_line_width(max(1.0, s * 0.006))
    g.stroke()
    # Bisel claro en la mitad superior del engranaje
    gear_path(g, c, c - s * 0.004, outer, 10, 0.2, 0.42)
    g.set_source_rgba(1, 0.95, 0.8, 0.18)
    g.set_line_width(max(1.0, s * 0.004))
    g.stroke()
    lamp_r = outer * 0.42 * 0.98
    draw_lamp(g, c, c, lamp_r, 4)
    gear_img = surface_to_image(gear)

    glow = glow_layer(s, lambda x: gear_path(x, c, c, outer, 10, 0.2, 0.0), AMBER, 0.35, s * 0.035)
    lamp_glow = glow_layer(s, lambda x: x.arc(c, c, lamp_r, 0, 2 * math.pi), AMBER_DEEP, 0.9, s * 0.03)

    out = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    for layer in layers:
        out = Image.alpha_composite(out, layer)
    out = Image.alpha_composite(out, plate)
    if not small:
        out = Image.alpha_composite(out, glow)
    out = Image.alpha_composite(out, gear_img)
    if not small:
        out = Image.alpha_composite(out, lamp_glow)
        # El piloto, otra vez encima de su resplandor
        lamp = cairo.ImageSurface(cairo.FORMAT_ARGB32, s, s)
        draw_lamp(cairo.Context(lamp), c, c, lamp_r, 4)
        out = Image.alpha_composite(out, surface_to_image(lamp))
    return out.resize((size, size), Image.LANCZOS)


def wizard_images():
    """Imágenes del asistente de Inno Setup (modern): lateral 164x314 y cabecera 55x55 (y a 2x)."""
    def side(w, h):
        img = Image.new("RGB", (w, h), "#%06x" % BACKGROUND)
        grad = Image.linear_gradient("L").resize((w, h)).point(lambda v: v * 0.5)
        hi = Image.new("RGB", (w, h), "#%06x" % BACKGROUND_HI)
        img = Image.composite(img, hi, grad)
        icon = render(int(w * 0.78))
        img.paste(icon, ((w - icon.width) // 2, int(h * 0.30) - icon.height // 2), icon)
        # El nombre como en la barra lateral: «AudioMaster» en latón (Cinzel Decorative) y «TOOL» espaciado
        draw = ImageDraw.Draw(img)
        title = ImageFont.truetype(os.path.join(FONTS, "CinzelDecorative-Bold.ttf"), int(w * 0.108))
        sub = ImageFont.truetype(os.path.join(FONTS, "ChakraPetch-SemiBold.ttf"), int(w * 0.085))
        y = int(h * 0.30) + icon.height // 2 + int(h * 0.05)
        text_w = draw.textlength("AudioMaster", font=title)
        mask = Image.new("L", (w, h), 0)
        ImageDraw.Draw(mask).text(((w - text_w) / 2, y), "AudioMaster", font=title, fill=255)
        brass = Image.new("RGB", (w, h))
        bbox = mask.getbbox() or (0, 0, w, h)
        for row in range(h):
            t = min(1.0, max(0.0, (row - bbox[1]) / max(1, bbox[3] - bbox[1])))
            a, b2 = (BRASS_LIGHT, BRASS) if t < 0.45 else (BRASS, BRASS_DARK)
            u = t / 0.45 if t < 0.45 else (t - 0.45) / 0.55
            colour = tuple(int(((a >> k & 255) * (1 - u)) + ((b2 >> k & 255) * u)) for k in (16, 8, 0))
            brass.paste(colour, (0, row, w, row + 1))
        img.paste(brass, (0, 0), mask)
        label = "T O O L"
        draw.text(((w - draw.textlength(label, font=sub)) / 2, y + int(w * 0.17)), label, font=sub, fill="#%06x" % 0x9E917C)
        # Línea de latón al borde derecho, como la barra lateral del programa
        edge = Image.new("RGB", (max(1, w // 160), h), "#%06x" % BRASS)
        img.paste(edge, (w - edge.width, 0))
        return img

    def header(n):
        img = Image.new("RGB", (n, n), "#ffffff")
        icon = render(n)
        img.paste(icon, (0, 0), icon)
        return img

    side(164, 314).save(os.path.join(HERE, "asistente-grande.bmp"))
    side(328, 628).save(os.path.join(HERE, "asistente-grande@2x.bmp"))
    header(55).save(os.path.join(HERE, "asistente-pequeno.bmp"))
    header(110).save(os.path.join(HERE, "asistente-pequeno@2x.bmp"))


def main():
    sizes = [16, 20, 24, 32, 40, 48, 64, 96, 128, 256]
    images = {n: render(n) for n in sizes}
    images[256].save(os.path.join(HERE, "AudioMasterTool.ico"), format="ICO",
                     sizes=[(n, n) for n in sizes], append_images=[images[n] for n in sizes if n != 256])
    render(512).save(os.path.join(HERE, "icono-512.png"))
    images[256].save(os.path.join(HERE, "icono-256.png"))
    images[32].save(os.path.join(HERE, "icono-32.png"))
    wizard_images()
    print("Icono generado en", HERE)


if __name__ == "__main__":
    main()
