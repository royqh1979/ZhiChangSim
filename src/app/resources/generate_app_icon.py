from pathlib import Path

from PIL import Image, ImageDraw

SIZE = 1024
OUTPUT = Path(__file__).resolve().parent

TOP_START = (150, 480)
TOP_C1 = (120, 230)
TOP_C2 = (380, 105)
TOP_END = (600, 190)
TOP_C3 = (735, 235)
TOP_C4 = (820, 320)
TOP_TIP = (855, 455)
BOTTOM_START = (874, 544)
BOTTOM_C1 = (904, 794)
BOTTOM_C2 = (644, 919)
BOTTOM_END = (424, 834)
BOTTOM_C3 = (289, 789)
BOTTOM_C4 = (204, 704)
BOTTOM_TIP = (169, 569)
CYAN = (77, 232, 210, 255)
BLUE = (101, 169, 255, 255)
WHITE = (244, 251, 255, 255)


def cubic(p0, p1, p2, p3, steps=48):
    points = []
    for index in range(steps + 1):
        t = index / steps
        u = 1.0 - t
        points.append((
            u ** 3 * p0[0] + 3 * u * u * t * p1[0] + 3 * u * t * t * p2[0] + t ** 3 * p3[0],
            u ** 3 * p0[1] + 3 * u * u * t * p1[1] + 3 * u * t * t * p2[1] + t ** 3 * p3[1]
        ))
    return points


def smooth_line(draw, points, color, width):
    draw.line(points, fill=color, width=width, joint="curve")
    radius = width / 2
    for x, y in points[::3]:
        draw.ellipse((x - radius, y - radius, x + radius, y + radius), fill=color)


def make_image():
    image = Image.new("RGBA", (SIZE, SIZE), (0, 0, 0, 0))
    gradient = Image.new("RGBA", (SIZE, SIZE))
    pixels = gradient.load()
    for y in range(SIZE):
        ratio = y / (SIZE - 1)
        color = (
            round(7 + 8 * ratio),
            round(24 + 29 * ratio),
            round(39 + 32 * ratio),
            255
        )
        for x in range(SIZE):
            pixels[x, y] = color
    mask = Image.new("L", (SIZE, SIZE), 0)
    ImageDraw.Draw(mask).rounded_rectangle((36, 36, 988, 988), radius=220, fill=255)
    image.paste(gradient, (0, 0), mask)
    draw = ImageDraw.Draw(image)
    draw.rounded_rectangle((42, 42, 982, 982), radius=210, outline=(77, 232, 210, 70), width=8)
    draw.line((116, 512, 320, 512), fill=CYAN, width=42)
    draw.polygon(((320, 465), (376, 512), (320, 559)), fill=CYAN)
    draw.line((704, 512, 908, 512), fill=CYAN, width=42)
    draw.polygon(((908, 465), (964, 512), (908, 559)), fill=CYAN)
    top = cubic(TOP_START, TOP_C1, TOP_C2, TOP_END) + cubic(TOP_END, TOP_C3, TOP_C4, TOP_TIP)[1:]
    bottom = cubic(BOTTOM_START, BOTTOM_C1, BOTTOM_C2, BOTTOM_END) + cubic(BOTTOM_END, BOTTOM_C3, BOTTOM_C4, BOTTOM_TIP)[1:]
    smooth_line(draw, top, CYAN, 44)
    smooth_line(draw, bottom, CYAN, 44)
    draw.polygon(((855, 455), (766, 439), (842, 367)), fill=CYAN)
    draw.polygon(((169, 569), (258, 585), (182, 657)), fill=CYAN)
    draw.rounded_rectangle((300, 350, 724, 674), radius=40, fill=WHITE, outline=BLUE, width=28)
    draw.line((376, 512, 648, 512), fill=BLUE, width=26)
    draw.polygon(((648, 468), (704, 512), (648, 556)), fill=BLUE)
    return image


def write_svg():
    svg = f'''<svg xmlns="http://www.w3.org/2000/svg" width="1024" height="1024" viewBox="0 0 1024 1024">
  <defs>
    <linearGradient id="bg" x1="0" y1="0" x2="0" y2="1">
      <stop offset="0" stop-color="#071827"/>
      <stop offset="1" stop-color="#0f3547"/>
    </linearGradient>
  </defs>
  <rect x="36" y="36" width="952" height="952" rx="220" fill="url(#bg)"/>
  <rect x="42" y="42" width="940" height="940" rx="210" fill="none" stroke="#4de8d2" stroke-opacity=".27" stroke-width="8"/>
  <path d="M116 512H320M704 512H908" fill="none" stroke="#4de8d2" stroke-width="42"/>
  <path d="M320 465 376 512 320 559ZM908 465 964 512 908 559Z" fill="#4de8d2"/>
  <path d="M150 480C120 230 380 105 600 190C735 235 820 320 855 455" fill="none" stroke="#4de8d2" stroke-width="44" stroke-linecap="round"/>
  <path d="M874 544C904 794 644 919 424 834C289 789 204 704 169 569" fill="none" stroke="#4de8d2" stroke-width="44" stroke-linecap="round"/>
  <path d="M855 455 766 439 842 367ZM169 569 258 585 182 657Z" fill="#4de8d2"/>
  <rect x="300" y="350" width="424" height="324" rx="40" fill="#f4fbff" stroke="#65a9ff" stroke-width="28"/>
  <path d="M376 512H648" fill="none" stroke="#65a9ff" stroke-width="26"/>
  <path d="M648 468 704 512 648 556Z" fill="#65a9ff"/>
</svg>
'''
    (OUTPUT / "icons" / "application.svg").write_text(svg, encoding="utf-8")


def main():
    (OUTPUT / "icons").mkdir(exist_ok=True)
    write_svg()
    image = make_image()
    image.save(OUTPUT / "ZhiChangSim.png")
    sizes = [(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)]
    image.save(OUTPUT / "ZhiChangSim.ico", sizes=sizes)
    image.save(OUTPUT / "ZhiChangSim.icns")
    print("Generated application SVG, PNG, ICO, and ICNS")


if __name__ == "__main__":
    main()
