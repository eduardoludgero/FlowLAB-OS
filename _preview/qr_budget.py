"""Quantos pontos de um ensaio cabem num QR de 1273 bytes sem perder a forma da curva?

Compara decimação uniforme com simplificação Ramer-Douglas-Peucker (RDP), que preserva picos e
quedas. Usa as mesmas curvas de Assays.cpp.
"""
import math

RUN = 5.0
LIMIT = 1273          # lvgl_qr_set_data
HEADER = 90           # "CELULACARGA v1\nensaio=...;data=...;taxa=...;n=...\nd(mm);F(N)\n"


def trajectory(name, maxf, maxd, sign, cyclic, points, rate):
    n = int(RUN * rate)
    out = []
    for i in range(n + 1):
        p = i / n
        if cyclic:
            osc = math.sin(2 * math.pi * 6.0 * p)
            f, d = maxf * (0.35 + 0.30 * osc), maxd * (0.85 * p + 0.05 * osc)
        else:
            last = len(points) - 1
            pos = p * last
            i0 = min(int(pos), max(last - 1, 0))
            frac = pos - i0
            a, b = points[i0], points[min(i0 + 1, last)]
            f = maxf * (a[0] + (b[0] - a[0]) * frac)
            d = maxd * (a[1] + (b[1] - a[1]) * frac)
        out.append((d * sign, f * sign))
    return out


def rdp(points, epsilon):
    if len(points) < 3:
        return points
    x0, y0 = points[0]
    x1, y1 = points[-1]
    dx, dy = x1 - x0, y1 - y0
    norm = math.hypot(dx, dy) or 1.0
    worst, index = 0.0, 0
    for i in range(1, len(points) - 1):
        px, py = points[i]
        d = abs(dy * (px - x0) - dx * (py - y0)) / norm
        if d > worst:
            worst, index = d, i
    if worst > epsilon:
        left = rdp(points[:index + 1], epsilon)
        right = rdp(points[index:], epsilon)
        return left[:-1] + right
    return [points[0], points[-1]]


def uniform(points, keep):
    step = max(1, len(points) // keep)
    return points[::step]


def encode(points, assay, rate, decimals=(2, 1)):
    lines = [f"CELULACARGA v1",
             f"ensaio={assay};data=2026-12-06 22:42;taxa={rate:g}S/s;n={len(points)}",
             "d(mm);F(N)"]
    for d, f in points:
        lines.append(f"{d:.{decimals[0]}f};{f:.{decimals[1]}f}")
    return "\n".join(lines)


def rdp_with_index(points, epsilon):
    """RDP que devolve os índices mantidos (a curva é parametrizada pelo tempo)."""
    kept = [0, len(points) - 1]

    def recurse(lo, hi):
        if hi <= lo + 1:
            return
        x0, y0 = points[lo]
        x1, y1 = points[hi]
        dx, dy = x1 - x0, y1 - y0
        norm = math.hypot(dx, dy) or 1.0
        worst, index = 0.0, -1
        for i in range(lo + 1, hi):
            px, py = points[i]
            d = abs(dy * (px - x0) - dx * (py - y0)) / norm
            if d > worst:
                worst, index = d, i
        if worst > epsilon and index > 0:
            kept.append(index)
            recurse(lo, index)
            recurse(index, hi)

    recurse(0, len(points) - 1)
    return sorted(set(kept))


def error(original, kept):
    """Erro máximo de força (em % da escala) ao reconstruir pelos pontos mantidos."""
    if len(kept) < 2:
        return 100.0
    maxf = max(abs(f) for _, f in original) or 1.0
    worst = 0.0
    for i in range(len(original)):
        j = 0
        while j + 2 < len(kept) and kept[j + 1] <= i:
            j += 1
        i0, i1 = kept[j], kept[j + 1]
        span = i1 - i0
        t = 0.0 if span == 0 else (i - i0) / span
        guess = original[i0][1] + (original[i1][1] - original[i0][1]) * t
        worst = max(worst, abs(guess - original[i][1]))
    return 100.0 * worst / maxf


CASES = [
    ("Aderência", 350.0, 22.0, +1, 0, [(0, 0), (.55, .12), (.90, .35), (1, .55), (.90, .80), (.45, .95), (.10, 1)]),
    ("Tração", 1500.0, 35.0, +1, 0, [(0, 0), (.55, .15), (.80, .30), (1, .52), (.78, .72), (.58, .88), (.52, 1)]),
    ("Esmagamento", 1800.0, 25.0, -1, 0, [(0, 0), (.55, .15), (.40, .28), (.70, .40), (.55, .55), (.85, .70), (.75, .85), (1, 1)]),
    ("Fadiga", 800.0, 6.0, +1, 1, [(0, 0), (1, 1)]),
]

print(f"{'ensaio':<13}{'taxa':>7}{'amostras':>10}{'uniforme':>10}{'RDP':>6}{'bytes':>8}{'erro RDP':>10}")
print("-" * 66)
for name, maxf, maxd, sign, cyclic, pts in CASES:
    for rate in (10, 100, 5000):
        full = trajectory(name, maxf, maxd, sign, cyclic, pts, rate)
        norm = [(d / (maxd or 1.0), f / (maxf or 1.0)) for d, f in full]
        kept = rdp_with_index(norm, 0.01)
        simplified = [full[i] for i in kept]
        u = uniform(full, 80)
        text = encode(simplified, name, rate)
        print(f"{name:<13}{rate:>5} S/s{len(full):>10}{len(u):>10}{len(simplified):>6}"
              f"{len(text.encode('utf-8')):>8}{error(full, kept):>9.1f}%")

print(f"\nlimite do QR: {LIMIT} bytes (com cabeçalho de {HEADER} bytes de folga)")


