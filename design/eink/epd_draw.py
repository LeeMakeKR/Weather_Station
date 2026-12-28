"""1비트 전자잉크 화면을 그리는 도구: 한글(HangulDisp 폰트), 영문·숫자(TTF), 날씨 아이콘.

한글은 펌웨어와 같은 16x16 글리프와 벌 규칙을 쓰므로 실제 화면과 같은 글자 모양이 나온다.
배율은 라이브러리가 지원하는 1배와 2배만 쓴다.
"""
import math
import re
from functools import lru_cache
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[2]
TTF_BOLD = ROOT / "fonts/nanum/NanumGothicBold.ttf"
TTF_BIG = ROOT / "fonts/nanum/NanumGothicExtraBold.ttf"
BLACK, WHITE = 0, 1

# HangulDisp.h의 벌 선택 표
CHO_NO_JONG = [0, 0, 0, 0, 0, 0, 0, 0, 1, 3, 3, 3, 1, 2, 4, 4, 4, 2, 1, 3, 0]
CHO_JONG = [5, 5, 5, 5, 5, 5, 5, 5, 6, 7, 7, 7, 6, 6, 7, 7, 7, 6, 6, 7, 5]
JONG_BUL = [0, 2, 0, 2, 1, 2, 1, 2, 3, 0, 2, 1, 3, 3, 1, 2, 1, 3, 3, 1, 1]


class HangulFont:
    def __init__(self, header: Path):
        body = header.read_text(encoding="utf-8", errors="replace")
        body = body[body.index("PROGMEM = {"):]
        body = re.sub(r"//.*", "", body[: body.index("};")])
        self.data = bytes(int(v, 16) for v in re.findall(r"0x([0-9A-Fa-f]{2})", body))
        if len(self.data) != 11520:
            raise ValueError(f"{header.name}: 11520바이트가 아님 ({len(self.data)})")

    @lru_cache(maxsize=None)
    def rows(self, ch):
        code = ord(ch) - 0xAC00
        cho, jung, jong = code // 588, code % 588 // 28, code % 28
        cb = (CHO_JONG if jong else CHO_NO_JONG)[jung]
        jb = (0 if cho in (0, 15) else 1) + (2 if jong else 0)
        # 폰트 데이터의 0번 초성·중성은 빈 칸이므로 1을 더한다
        ids = [cb * 20 + cho + 1, 160 + jb * 22 + jung + 1]
        if jong:
            ids.append(248 + JONG_BUL[jung] * 28 + jong)
        rows = [0] * 16
        for g in ids:
            for y in range(16):
                rows[y] |= self.data[g * 32 + y * 2] << 8 | self.data[g * 32 + y * 2 + 1]
        return rows


@lru_cache(maxsize=None)
def ttf(path, size):
    return ImageFont.truetype(str(path), size)


def is_hangul(ch):
    return 0xAC00 <= ord(ch) <= 0xD7A3


class Canvas:
    def __init__(self, w, h, font: HangulFont):
        self.w, self.h, self.font = w, h, font
        self.img = Image.new("1", (w, h), WHITE)
        self.d = ImageDraw.Draw(self.img)
        self.d.fontmode = "1"
        self.overflow = []

    # ---- 글자 ----
    def width(self, text, scale=1):
        f = ttf(TTF_BOLD, 15 * scale)
        return sum(16 * scale if is_hangul(c) else 6 * scale if c == " "
                   else round(f.getlength(c)) for c in text)

    def text(self, x, y, text, scale=1, align="l", color=BLACK):
        """y는 16*scale 높이 글자 상자의 위쪽."""
        w = self.width(text, scale)
        x -= {"l": 0, "c": w // 2, "r": w}[align]
        if x < 0 or x + w > self.w or y < 0 or y + 16 * scale > self.h:
            self.overflow.append(text)
        f = ttf(TTF_BOLD, 15 * scale)
        for c in text:
            if is_hangul(c):
                for r, bits in enumerate(self.font.rows(c)):
                    for b in range(16):
                        if bits & (0x8000 >> b):
                            px, py = x + b * scale, y + r * scale
                            self.d.rectangle((px, py, px + scale - 1, py + scale - 1), fill=color)
                x += 16 * scale
            elif c == " ":
                x += 6 * scale
            else:
                self.d.text((x, y + 13 * scale), c, font=f, fill=color, anchor="ls")
                x += round(f.getlength(c))
        return x

    def big_temp(self, x, y, value, size, max_w, align="l"):
        """큰 기온 숫자. y는 숫자 위쪽. max_w를 넘으면 들어갈 때까지 글자를 줄인다."""
        while True:
            f, u = ttf(TTF_BIG, size), ttf(TTF_BIG, max(14, size * 2 // 5))
            l, t, r, b = f.getbbox(value, anchor="ls")
            total = r - l + 3 + round(u.getlength("°C"))
            if total <= max_w:
                break
            size -= 1
        x -= {"l": 0, "c": total // 2, "r": total}[align]
        if x < 0 or x + total > self.w:
            self.overflow.append(value)
        self.d.text((x - l, y - t), value, font=f, fill=BLACK, anchor="ls")
        ut = u.getbbox("°C", anchor="ls")[1]
        self.d.text((x + r - l + 3, y - ut), "°C", font=u, fill=BLACK, anchor="ls")

    def num(self, x, y, text, size, align="l"):
        """한글이 없는 값. y는 숫자 위쪽."""
        f = ttf(TTF_BOLD, size)
        w = round(f.getlength(text))
        x -= {"l": 0, "c": w // 2, "r": w}[align]
        if x < 0 or x + w > self.w or y < 0 or y + size * 3 // 4 > self.h:
            self.overflow.append(text)
        self.d.text((x, y - f.getbbox("0", anchor="ls")[1]), text, font=f, fill=BLACK, anchor="ls")

    # ---- 도형 ----
    def hline(self, y, x0=0, x1=None):
        self.d.line((x0, y, self.w - 1 if x1 is None else x1, y), fill=BLACK)

    def vline(self, x, y0, y1):
        self.d.line((x, y0, x, y1), fill=BLACK)

    def bar(self, x0, y0, x1, y1):
        self.d.rectangle((x0, y0, x1, y1), fill=BLACK)

    def icon(self, name, x, y, size):
        mask = render_icon(name, size)
        self.img.paste(BLACK, (x, y), mask)


@lru_cache(maxsize=None)
def render_icon(name, size):
    """100x100 좌표로 그린 뒤 줄여서 1비트 마스크로 만든다."""
    k = 10
    im = Image.new("L", (100 * k, 100 * k), 0)
    d = ImageDraw.Draw(im)
    lw = max(5, 170 / size)  # 작은 아이콘도 선이 약 2픽셀이 되게 한다

    def disc(cx, cy, r, v=255):
        d.ellipse([(cx - r) * k, (cy - r) * k, (cx + r) * k, (cy + r) * k], fill=v)

    def line(pts, w=lw):
        d.line([(px * k, py * k) for px, py in pts], fill=255, width=round(w * k), joint="curve")
        for p in (pts[0], pts[-1]):
            disc(*p, w / 2)

    def sun(cx, cy, r, r1, r2, rays=range(8)):
        disc(cx, cy, r)
        for i in rays:
            a = i * math.pi / 4
            line([(cx + r1 * math.cos(a), cy + r1 * math.sin(a)),
                  (cx + r2 * math.cos(a), cy + r2 * math.sin(a))])

    def cloud(ox, oy, s, fill=0):
        parts = [(24, 46, 18), (48, 32, 25), (74, 46, 18)]
        for grow, v in ((lw * 1.7, 0), (0, 255), (-lw, fill)):
            for cx, cy, r in parts:
                disc(ox + cx * s, oy + cy * s, r * s + grow, v)
            d.rectangle([(ox + 24 * s) * k, (oy + 40 * s) * k,
                         (ox + 74 * s) * k, (oy + 64 * s + grow) * k], fill=v)

    if name == "맑음":
        sun(50, 50, 21, 32, 45)
    elif name == "구름많음":
        sun(36, 36, 18, 26, 34, rays=range(3, 8))  # 구름에 가리는 쪽은 뺀다
        cloud(16, 34, 0.84)
    elif name == "흐림":
        cloud(1, 18, 1.0)
    elif name in ("비", "눈", "비/눈"):
        cloud(6, 4, 0.9)
        for i, cx in enumerate((28, 50, 72)):
            snow = name == "눈" or (name == "비/눈" and i % 2)
            if snow:
                disc(cx, 80 if i % 2 == 0 else 88, max(6, lw * 0.75))
            else:
                line([(cx + 4, 72), (cx - 4, 92)])
    elif name == "습도":
        d.polygon([(50 * k, 6 * k), (24 * k, 54 * k), (76 * k, 54 * k)], fill=255)
        disc(50, 64, 29)
    elif name == "바람":
        line([(8, 36), (58, 36)])
        d.arc([44 * k, 8 * k, 76 * k, 40 * k], 180, 90, fill=255, width=round(lw * k))
        line([(8, 56), (80, 56)])
        line([(8, 76), (50, 76)])
        d.arc([64 * k, 52 * k, 94 * k, 86 * k], 270, 170, fill=255, width=round(lw * k))
    elif name == "우산":
        d.pieslice([8 * k, 12 * k, 92 * k, 96 * k], 180, 360, fill=255)
        line([(50, 50), (50, 82)])
        d.arc([(50 - lw / 2) * k, 70 * k, 74 * k, 94 * k], 0, 180, fill=255, width=round(lw * k))
    else:
        raise KeyError(name)
    im = im.resize((size, size), Image.BOX)
    return im.point(lambda v: 255 if v >= 128 else 0).convert("1")
