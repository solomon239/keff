from pathlib import Path

from PIL import Image, ImageDraw

size = 1024
image = Image.new("RGBA", (size, size), (0, 0, 0, 0))
background = Image.new("RGBA", (size, size), (0, 0, 0, 0))
draw = ImageDraw.Draw(background)
for y in range(size):
    t = y / (size - 1)
    colour = (int(0x2F + (0x1B - 0x2F) * t), int(0x6F + (0x3F - 0x6F) * t), int(0xD6 + (0x8A - 0xD6) * t), 255)
    draw.line([(0, y), (size, y)], fill=colour)
mask = Image.new("L", (size, size), 0)
ImageDraw.Draw(mask).rounded_rectangle([32, 32, size - 32, size - 32], radius=224, fill=255)
image.paste(background, (0, 0), mask)

for angle in (0, 60, 120):
    orbit = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    ImageDraw.Draw(orbit).ellipse([size / 2 - 352, size / 2 - 136, size / 2 + 352, size / 2 + 136], outline=(255, 255, 255, 255), width=50)
    orbit = orbit.rotate(angle, resample=Image.BICUBIC)
    image = Image.alpha_composite(image, orbit)

nucleus = Image.new("RGBA", (size, size), (0, 0, 0, 0))
ImageDraw.Draw(nucleus).ellipse([size / 2 - 88, size / 2 - 88, size / 2 + 88, size / 2 + 88], fill=(255, 193, 77, 255))
image = Image.alpha_composite(image, nucleus)

out = Path(__file__).resolve().parent.parent / "resources"
image.save(out / "keff.png")
image.save(out / "keff.ico", sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])
