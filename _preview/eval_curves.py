"""Avalia as curvas simuladas de todos os ensaios (mesmos dados de Assays.cpp / SensorAds1261.cpp).

Gera um HTML com 12 painéis (uma curva por ensaio) e um comparativo do ensaio de tração entre a
renderização antiga (bins de força com min/máx → barras verticais) e a nova (polilinha cronológica).

Uso: python eval_curves.py <saida.html>
"""
import math
import sys

RUN_DURATION = 5.0
SAMPLES = 200

PROFILES = [
    ("Aderência", 350.0, 22.0, +1, 0, [(0, 0), (.55, .12), (.90, .35), (1, .55), (.90, .80), (.45, .95), (.10, 1)]),
    ("Arrancamento", 1200.0, 10.0, +1, 0, [(0, 0), (.30, .25), (.65, .50), (.95, .72), (1, .85), (.35, .95), (.15, 1)]),
    ("Atrito", 180.0, 32.0, +1, 0, [(0, 0), (.30, .15), (.55, .30), (.45, .45), (.60, .60), (.50, .75), (.55, .90), (.45, 1)]),
    ("Cisalhamento", 900.0, 8.0, +1, 0, [(0, 0), (.60, .20), (.90, .38), (1, .52), (.95, .80), (.92, 1)]),
    ("Compressão", 2000.0, 12.0, -1, 0, [(0, 0), (.35, .20), (.60, .42), (.82, .70), (1, 1)]),
    ("Descolamento", 260.0, 28.0, +1, 0, [(0, 0), (.70, .10), (1, .30), (.95, .50), (1, .70), (.92, .90), (.60, 1)]),
    ("Dobramento", 600.0, 18.0, +1, 0, [(0, 0), (.45, .15), (.80, .32), (1, .45), (.60, .62), (.35, .82), (.25, 1)]),
    ("Embutimento", 1500.0, 20.0, +1, 0, [(0, 0), (.35, .18), (.70, .35), (.95, .50), (.85, .65), (.95, .80), (.90, 1)]),
    ("Esmagamento", 1800.0, 25.0, -1, 0, [(0, 0), (.55, .15), (.40, .28), (.70, .40), (.55, .55), (.85, .70), (.75, .85), (1, 1)]),
    ("Fadiga", 800.0, 6.0, +1, 1, [(0, 0), (1, 1)]),
    ("Flexão", 700.0, 14.0, +1, 0, [(0, 0), (.50, .18), (.85, .34), (1, .50), (.45, .72), (.30, 1)]),
    ("Tração", 1500.0, 35.0, +1, 0, [(0, 0), (.55, .15), (.80, .30), (1, .52), (.78, .72), (.58, .88), (.52, 1)]),
]


def trajectory(profile):
    """Pontos (força, deformação) na ordem em que o ensaio acontece."""
    _, max_force, max_disp, sign, cyclic, points = profile
    out = []
    for i in range(SAMPLES + 1):
        p = i / SAMPLES
        if cyclic:
            osc = math.sin(2 * math.pi * 6.0 * p)
            f = max_force * (0.35 + 0.30 * osc)
            d = max_disp * (0.85 * p + 0.05 * osc)
        else:
            last = len(points) - 1
            pos = p * last
            i0 = min(int(pos), max(last - 1, 0))
            frac = pos - i0
            a, b = points[i0], points[min(i0 + 1, last)]
            f = max_force * (a[0] + (b[0] - a[0]) * frac)
            d = max_disp * (a[1] + (b[1] - a[1]) * frac)
        out.append((f * sign, d * sign))
    return out


def extents(profile):
    _, max_force, max_disp, sign, _, _ = profile
    if sign < 0:
        return (-max_force * 1.05, 0.0, -max_disp * 1.10, 0.0)
    return (0.0, max_force * 1.05, 0.0, max_disp * 1.10)


def axes(profile, w, h, pad):
    x0, x1, y0, y1 = extents(profile)

    def px(f):
        return pad + (f - x0) / (x1 - x0) * (w - 2 * pad)

    def py(d):
        return (h - pad) - (d - y0) / (y1 - y0) * (h - 2 * pad)

    return px, py


def grid_svg(w, h, pad):
    parts = []
    for i in range(1, 4):
        gx = pad + i * (w - 2 * pad) / 4
        gy = pad + i * (h - 2 * pad) / 4
        parts.append(f'<line x1="{gx:.1f}" y1="{pad}" x2="{gx:.1f}" y2="{h - pad}" stroke="#26303f"/>')
        parts.append(f'<line x1="{pad}" y1="{gy:.1f}" x2="{w - pad}" y2="{gy:.1f}" stroke="#26303f"/>')
    return "".join(parts)


def panel(profile, mode, w=230, h=190, pad=8):
    name, max_force, max_disp, sign, cyclic, _ = profile
    px, py = axes(profile, w, h, pad)
    pts = trajectory(profile)

    if mode == "line":
        body = '<polyline points="' + " ".join(f"{px(f):.1f},{py(d):.1f}" for f, d in pts) + \
               '" fill="none" stroke="#3ddc84" stroke-width="1.8"/>'
    else:
        # Renderização antiga: 512 bins de força com min/máx de deformação → barra vertical por coluna.
        bins = 512
        lo = [float("inf")] * bins
        hi = [float("-inf")] * bins
        x0, x1, _, _ = extents(profile)
        span = x1 - x0
        for f, d in pts:
            b = int((f - x0) / span * (bins - 1) + 0.5)
            b = min(max(b, 0), bins - 1)
            lo[b] = min(lo[b], d)
            hi[b] = max(hi[b], d)
        seg = []
        for column in range(w - 2 * pad):
            f0 = x0 + span * column / (w - 2 * pad)
            f1 = x0 + span * (column + 1) / (w - 2 * pad)
            b0 = min(max(int((f0 - x0) / span * (bins - 1) + 0.5), 0), bins - 1)
            b1 = min(max(int((f1 - x0) / span * (bins - 1) + 0.5), 0), bins - 1)
            if b1 < b0:
                b0, b1 = b1, b0
            ylo, yhi = float("inf"), float("-inf")
            for b in range(b0, b1 + 1):
                if hi[b] >= lo[b]:
                    ylo = min(ylo, lo[b])
                    yhi = max(yhi, hi[b])
            if yhi < ylo:
                continue
            x = pad + column
            seg.append(f'<line x1="{x}" y1="{py(yhi):.1f}" x2="{x}" y2="{py(ylo):.1f}" stroke="#3ddc84"/>')
        body = "".join(seg)

    return f"""<figure>
  <svg width="{w}" height="{h}" viewBox="0 0 {w} {h}">
    <rect width="{w}" height="{h}" fill="#111722" rx="8"/>
    {grid_svg(w, h, pad)}
    <rect x="{pad}" y="{pad}" width="{w - 2 * pad}" height="{h - 2 * pad}" fill="none" stroke="#3d4a5f"/>
    {body}
    <text x="{pad + 5}" y="{h - pad - 5}" fill="#8d99ad" font-size="10">0</text>
    <text x="{w - pad - 46}" y="{h - pad - 5}" fill="#8d99ad" font-size="10">{max_force:.0f} N</text>
    <text x="{pad + 5}" y="{pad + 13}" fill="#8d99ad" font-size="10">{max_disp:.0f} mm</text>
  </svg>
  <figcaption>{name}{' · cíclico' if cyclic else ''}</figcaption>
</figure>"""


out = sys.argv[1] if len(sys.argv) > 1 else "_preview/curves_eval.html"
html = """<!DOCTYPE html><html lang="pt-BR"><head><meta charset="utf-8"><style>
 body{margin:0;background:#0c0d11;font-family:'Segoe UI',sans-serif;padding:20px;color:#dbe3ef}
 h2{font:600 16px 'Segoe UI';margin:0 0 4px 2px}
 h3{font:600 14px 'Segoe UI';margin:22px 0 10px 2px;color:#9fb3cc}
 .sheet{display:flex;flex-wrap:wrap;gap:14px;width:1260px}
 figure{margin:0} figcaption{color:#9aa6b8;font-size:13px;padding:6px 2px 0}
 .compare{display:flex;gap:26px;align-items:flex-start}
 .tag{font-size:12px;color:#8d99ad;margin-bottom:4px}
</style></head><body>
<h2>Curvas simuladas — 12 ensaios, 5 s, eixos Força (N) × Deformação (mm)</h2>
<div class="sheet">""" + "".join(panel(p, "line") for p in PROFILES) + """</div>
<h3>Defeito relatado: tração com “preenchimento”</h3>
<div class="compare">
  <div><div class="tag">antes — bins de força (min/máx por coluna)</div>""" + panel(PROFILES[11], "bins") + """</div>
  <div><div class="tag">agora — polilinha cronológica</div>""" + panel(PROFILES[11], "line") + """</div>
</div>
</body></html>"""
open(out, "w", encoding="utf-8").write(html)
print(out)
