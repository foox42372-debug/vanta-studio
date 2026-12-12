# Erzeugt Logo (PNG) und App-Icon (ICO). Aufruf: python3 assets/make_icon.py
from PIL import Image, ImageDraw
import os
S = 1024
img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
d = ImageDraw.Draw(img)
d.rounded_rectangle([32, 32, S - 32, S - 32], 224, fill=(18, 18, 22, 255), outline=(52, 44, 84, 255), width=12)
d.polygon([(200, 270), (370, 270), (512, 620), (654, 270), (824, 270), (590, 790), (434, 790)], fill=(124, 92, 255, 255))
d.ellipse([452, 210, 572, 330], fill=(236, 236, 242, 255))
here = os.path.dirname(os.path.abspath(__file__))
img.resize((512, 512), Image.LANCZOS).save(os.path.join(here, "logo.png"))
img.resize((256, 256), Image.LANCZOS).save(os.path.join(here, "vanta.ico"), sizes=[(s, s) for s in (16, 24, 32, 48, 64, 128, 256)])
