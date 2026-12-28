"""크기별 전자잉크 화면 시안을 실제 해상도의 1비트 PNG로 만든다.

사용법: python make_layouts.py [HangulDisp 저장소 경로]
경로를 생략하면 이 저장소 옆의 Hangul_Display_for_Arduino를 쓴다.
"""
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

from epd_draw import BLACK, ROOT, TTF_BOLD, WHITE, Canvas, HangulFont

HERE = Path(__file__).resolve().parent
KFONT = "H06_kr.h"

# 모두 예시 값이다. 실제 관측·예보가 아니다.
NOW = dict(place="서울 종로구", date="12월 27일", day="일요일", sky="구름많음",
           t="-2.5", feel="-6.5", hi="2", lo="-6", hum="65%", precip=("강우", "0mm"), pop="10%",
           wind="3.0m/s", wdir="북서", pm10=("보통", 45), pm25=("좋음", 12),
           brief=("오늘은 구름이 많고 밤에 흐려지겠습니다.", "내일은 맑고 아침 -5도, 낮 3도입니다."))
WEEK = [("월", "28", "맑음", -5, 3, 0), ("화", "29", "흐림", -3, 4, 30), ("수", "30", "눈", -4, 1, 70),
        ("목", "31", "구름많음", -8, -1, 20), ("금", "1", "맑음", -10, -2, 0),
        ("토", "2", "맑음", -7, 1, 10), ("일", "3", "비/눈", -2, 4, 60)]
HOURS = [("15", -2, "구름많음", 10), ("18", -3, "구름많음", 10), ("21", -4, "흐림", 20), ("0", -5, "흐림", 20),
         ("3", -5, "구름많음", 10), ("6", -5, "맑음", 0), ("9", -3, "맑음", 0), ("12", 1, "맑음", 0)]


def header(c, h, left, right):
    c.bar(0, 0, c.w - 1, h - 1)
    y = (h - 16) // 2
    c.text(5, y, left, color=WHITE)
    c.text(c.w - 5, y, right, align="r", color=WHITE)


def pair(c, x, y, label, value, size, right=None):
    """1배 한글 이름과 숫자 값. right를 주면 값을 오른쪽에 맞춘다."""
    c.text(x, y, label)
    ny = y + 13 - round(size * 0.72)
    if right is None:
        c.num(x + 16 * len(label) + 5, ny, value, size)
    else:
        c.num(right, ny, value, size, "r")


def s154(c):
    # 점 간격이 0.135mm라 1배 한글은 2.2mm밖에 안 된다. 값은 크게 쓴다.
    n = NOW
    header(c, 22, n["place"], n["date"])
    c.icon(n["sky"], 2, 24, 56)
    c.big_temp(196, 27, n["t"], 42, 134, "r")
    c.text(130, 62, n["sky"], align="c")
    pair(c, 6, 84, "최고", n["hi"] + "°", 25)
    pair(c, 106, 84, "최저", n["lo"] + "°", 25)
    c.hline(103)
    for i, (a, b) in enumerate((("습도", n["hum"]), n["precip"], ("확률", n["pop"]))):
        c.text(6, 104 + i * 32, a, 2)
        c.num(195, 110 + i * 32, b, 28, "r")


def s213(c):
    n = NOW
    header(c, 20, n["place"], n["date"])
    c.big_temp(4, 26, n["t"], 34, 116)
    pair(c, 5, 60, "최고", n["hi"] + "°", 20)
    pair(c, 5, 81, "최저", n["lo"] + "°", 20)
    c.text(5, 103, n["sky"])
    c.icon(n["sky"], 86, 82, 37)
    c.vline(126, 26, 118)
    for i, (a, b) in enumerate((("습도", n["hum"]), n["precip"], ("강수확률", n["pop"]),
                                (n["wdir"] + "풍", n["wind"]), ("미세", n["pm10"][0]))):
        c.text(131, 23 + i * 20, a)
        c.text(246, 23 + i * 20, b, align="r")


def s290(c):
    n = NOW
    header(c, 20, n["place"], n["date"])
    c.big_temp(4, 26, n["t"], 33, 104)
    pair(c, 4, 60, "최고", n["hi"] + "°", 18)
    pair(c, 4, 82, "최저", n["lo"] + "°", 18)
    c.text(4, 107, n["sky"])
    c.icon(n["sky"], 78, 88, 34)
    c.vline(114, 26, 122)
    for y, left, right in ((23, ("습도", n["hum"]), n["precip"]),
                           (44, ("확률", n["pop"]), ("체감", n["feel"] + "°"))):
        c.text(119, y, left[0])
        c.text(196, y, left[1], align="r")
        c.text(203, y, right[0])
        c.text(292, y, right[1], align="r")
    for y, a, b in ((65, "풍속", f'{n["wdir"]} {n["wind"]}'), (86, "미세먼지", n["pm10"][0]),
                    (107, "초미세먼지", n["pm25"][0])):
        c.text(119, y, a)
        c.text(292, y, b, align="r")


def gauge(c, x, y, w, value, bounds, h=7):
    """등급 4칸 막대. 현재 등급까지 채운다."""
    g = 1 + sum(value > b for b in bounds)
    s = w // 4
    for i in range(4):
        box = (x + i * s, y, x + i * s + s - 3, y + h)
        c.d.rectangle(box, outline=BLACK, fill=BLACK if i < g else WHITE)


def s420(c):
    n = NOW
    header(c, 24, n["place"], f'{n["date"]} {n["day"]}')
    c.icon(n["sky"], 4, 28, 88)
    c.big_temp(96, 36, n["t"], 48, 118)
    c.text(102, 86, n["sky"])
    c.text(102, 105, f'체감 {n["feel"]}°')
    pair(c, 8, 136, "최고", n["hi"] + "°", 30)
    pair(c, 112, 136, "최저", n["lo"] + "°", 30)
    c.vline(220, 32, 152)
    for i, (a, b) in enumerate((("습도", n["hum"]), n["precip"], ("강수확률", n["pop"]),
                                ("풍속", f'{n["wdir"]} {n["wind"]}'),
                                ("미세먼지", "%s %d" % n["pm10"]), ("초미세", "%s %d" % n["pm25"]))):
        c.text(227, 28 + i * 21, a)
        c.text(394, 28 + i * 21, b, align="r")
    c.hline(157)
    for i, (h, t, sky, pop) in enumerate(HOURS):
        x = 25 + i * 50
        c.text(x, 159, h + "시", align="c")
        c.text(x, 176, f"{t}°", align="c")
        c.text(x, 193, f"{pop}%", align="c")
    c.hline(211)
    for i, (day, date, sky, lo, hi, pop) in enumerate(WEEK):
        x = 4 + i * 56 + 28
        if i:
            c.vline(x - 28, 216, 296)
        c.text(x, 213, f"{day} {date}", align="c")
        c.icon(sky, x - 17, 230, 34)
        c.num(x, 267, f"{hi}/{lo}", 14, "c")
        c.text(x, 282, f"{pop}%", align="c")


def s750(c):
    n = NOW
    c.bar(0, 0, 799, 43)
    c.text(14, 6, n["place"], 2, color=WHITE)
    c.text(786, 6, f'{n["date"]} {n["day"]}', 2, "r", WHITE)
    # 현재
    c.icon(n["sky"], 10, 48, 124)
    c.big_temp(150, 58, n["t"], 76, 238)
    c.text(152, 132, n["sky"], 2)
    for x, a, b in ((14, "최고", n["hi"]), (136, "최저", n["lo"]), (258, "체감", n["feel"])):
        pair(c, x, 200, a, b + "°", 32)
    # 상세
    c.vline(396, 54, 218)
    for i, (a, b) in enumerate((("습도", n["hum"]), n["precip"], ("강수확률", n["pop"]),
                                (n["wdir"] + "풍", n["wind"]))):
        c.text(402, 50 + i * 43, a, 2)
        c.num(616, 56 + i * 43, b, 27, "r")
    c.vline(622, 54, 218)
    for y, a, (grade, v), bounds in ((50, "미세먼지", n["pm10"], (30, 80, 150)),
                                     (138, "초미세먼지", n["pm25"], (15, 35, 75))):
        c.text(632, y, a)
        c.text(632, y + 20, grade, 2)
        c.text(788, y, f"{v}㎍/㎥", align="r")
        gauge(c, 632, y + 62, 160, v, bounds)
    # 날씨 브리핑: 2배 글자로 두 줄
    c.hline(227)
    for i, line in enumerate(n["brief"]):
        c.text(14, 231 + i * 35, line, 2)
    # 3시간 간격
    c.hline(303)
    for i, (h, t, sky, pop) in enumerate(HOURS):
        x = i * 100
        c.text(x + 50, 306, h + "시", align="c")
        c.icon(sky, x + 6, 324, 38)
        c.num(x + 92, 327, f"{t}°", 22, "r")
        c.text(x + 92, 347, f"{pop}%", align="r")
    # 주간
    c.hline(367)
    for i, (day, date, sky, lo, hi, pop) in enumerate(WEEK):
        x0 = 8 + i * 112
        if i:
            c.vline(x0, 374, 474)
        c.text(x0 + 56, 371, f"{day} {date}일", align="c")
        c.icon(sky, x0 + 2, 390, 56)
        c.num(x0 + 108, 396, f"{hi}°", 26, "r")
        c.num(x0 + 108, 426, f"{lo}°", 26, "r")
        c.icon("우산", x0 + 26, 457, 18)
        c.text(x0 + 50, 457, f"{pop}%")


def setup(c):
    """첫 부팅 화면. 와이파이 이름과 주소는 예시다."""
    s = 2 if c.w == 800 else 1
    head = 1 if c.h < 180 else 2
    bar = 16 * head + (4 if head == 1 else 10)
    c.bar(0, 0, c.w - 1, bar - 1)
    c.text(c.w // 2, (bar - 16 * head) // 2, "처음 설정", head, "c", WHITE)
    size = {800: 80, 400: 50}.get(c.w, 32)
    items = [("1. 와이파이 연결", 16 * s), ("WeatherStation", 16 * s), ("2. 주소창에 입력", 16 * s),
             ("192.168.4.1", size * 3 // 4)]
    gap = (c.h - bar - sum(h for _, h in items)) // (len(items) + 1)
    y = bar + gap
    for t, h in items:
        if t[0] == "1" and t[1] == "9":
            c.num(c.w // 2, y, t, size, "c")
        else:
            c.text(c.w // 2, y, t, s, "c")
        y += h + gap


# 크기 이름, 가로, 세로, 그리는 함수
PANELS = [("1.54", 200, 200, s154), ("2.13", 250, 122, s213), ("2.9", 296, 128, s290),
          ("4.2", 400, 300, s420), ("7.5", 800, 480, s750)]


def overview(images, scale_of, path):
    f, small = ImageFont.truetype(str(TTF_BOLD), 30), ImageFont.truetype(str(TTF_BOLD), 20)
    pos = {"1.54": (40, 60), "2.13": (500, 60), "2.9": (1060, 60), "4.2": (40, 560), "7.5": (900, 560)}
    sheet = Image.new("RGB", (1760, 1240), (226, 226, 222))
    d = ImageDraw.Draw(sheet)
    for name, im in images.items():
        k = scale_of[name]
        x, y = pos[name]
        big = im.convert("L").resize((im.width * k, im.height * k), Image.NEAREST)
        d.text((x, y - 44), f'{name}"', font=f, fill=(20, 20, 20))
        d.text((x + 90, y - 34), f"{im.width}×{im.height}", font=small, fill=(70, 70, 70))
        d.rectangle((x - 3, y - 3, x + big.width + 2, y + big.height + 2), outline=(120, 120, 120), width=3)
        sheet.paste(big, (x, y))
    sheet.save(path)


def main():
    lib = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT.parent / "Hangul_Display_for_Arduino"
    font = HangulFont(lib / "HangulDisp/fonts" / KFONT)
    out = HERE / "png"
    out.mkdir(exist_ok=True)
    bad = False
    sets = {"weather": {}, "setup": {}}
    for name, w, h, draw in PANELS:
        for kind, fn in (("weather", draw), ("setup", setup)):
            c = Canvas(w, h, font)
            fn(c)
            c.img.save(out / f"{kind}_{name}in_{w}x{h}.png")
            sets[kind][name] = c.img
            if c.overflow:
                bad = True
                print(f"{name} {kind}: 화면 밖 글자 {c.overflow}")
    scales = {"1.54": 2, "2.13": 2, "2.9": 2, "4.2": 2, "7.5": 1}
    for kind, images in sets.items():
        overview(images, scales, out / f"overview_{kind}.png")
    return bad


if __name__ == "__main__":
    sys.exit(main())
