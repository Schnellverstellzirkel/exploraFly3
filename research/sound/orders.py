"""Small independent check of the four-blade source coefficients. No dependencies."""
from math import factorial, fsum, pi, sin, sqrt


def bessel(n, x):
    return fsum(((-1) ** k * (0.5 * x) ** (2 * k + n)) /
                (factorial(k) * factorial(n + k)) for k in range(50))


def series(mach):
    x = 4 * mach * mach
    a = 1
    for divisor in (60, 45, 32, 21, 12, 5):
        a = 1 - x * a / divisor
    return x * x * a / (24 * .05898842)


def interpolation(order):
    table = [sin(2 * pi * order * i / 512) for i in range(513)]
    errors = []
    for pos in range(65536):
        index, fraction = divmod(pos, 128)
        estimate = table[index] + (table[index + 1] - table[index]) * (fraction / 128)
        errors.append((estimate - sin(2 * pi * order * pos / 65536)) ** 2)
    return sqrt(fsum(errors) / len(errors))


if __name__ == "__main__":
    for m in (.585, .65):
        levels = [h * bessel(4*h, 4*h*m) / bessel(4, 4*m) for h in range(1, 11)]
        print(f"M={m:.3f}", [round(x, 3) for x in levels])
    worst = max(abs(series(i / 1000) - bessel(4, 4 * i / 1000) / .05898842)
                for i in range(861))
    print("Maximum normalized J4 approximation error", worst)
    print("Lookup RMS error for 1st and 10th partial", interpolation(1), interpolation(10))
    assert worst < 2e-6
