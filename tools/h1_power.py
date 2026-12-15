"""Volti H1. Calculs statiques de présélection, unités SI sauf indication."""
from math import sqrt


def divider(top, bottom, low, high, tolerance=0.001, leakage=0):
    """Seuils extrêmes avec deux résistances et courant de fuite de signe inconnu."""
    return tuple(v * (1 + top * (1 + t) / (bottom * (1 - t)))
                 + sign * leakage * top * (1 + t)
                 for v, t, sign in ((low, -tolerance, -1), (high, tolerance, 1)))


def tps2553(r_kohm):
    """Courant de limitation (A), équations TI 1 et 3, résistance 1 %."""
    return 25.230 / (r_kohm * 1.01)**1.016, 22.980 / (r_kohm * .99)**.94


def main():
    ov = divider(2_540_000, 20_000, .4925, .5075, leakage=10e-9)
    uv = divider(2_000_000, 220_000, .4925, .5075 + .032, leakage=10e-9)
    out = divider(100_000, 24_900, .985, 1.015)
    led, dmx = tps2553(47.5), tps2553(68.1)
    for name, pair in [('OV montée V', ov), ('UV chute min / reprise max V', uv),
                       ('Buck V', out), ('LED A', led), ('DMX A', dmx)]:
        print(f'{name}  {pair[0]:.3f} .. {pair[1]:.3f}')
    print(f'Ponts à 60 V  {60e6 * (1/2560000 + 1/2220000):.1f} µA')
    print(f'RT pour 400 kHz  {30970 * 400**-1.027:.2f} kΩ')
    print(f'Charge à la limite des deux sorties  {.7 + led[1] + dmx[1]:.3f} A')
    for vin in (6, 7, 12, 24, 54.6, 58.8, 60):
        # Scénario de chute, sans valeur garantie pour la diode ni les FET.
        vf, resistance, eta = .8, .12, .85
        for load in (.7, 1.6):
            v = vin - vf
            current = (v - sqrt(v*v - 4*resistance*out[1]*load/eta))/(2*resistance)
            headroom = v - resistance*current - out[1]
            print(f'{vin:4.1f} V, {load:.1f} A sortie  entrée {current:.3f} A, '
                  f'diode {vf*current:.3f} W, marge avant buck {headroom:.3f} V')
    for inductance, freq in [(15e-6, 400e3), (12e-6, 320e3)]:
        ripple = out[1] * (1 - out[1]/75)/(inductance*freq)
        print(f'Ondulation à 75 V  {ripple:.3f} A, crête à 1,6 A  {1.6+ripple/2:.3f} A')
    if not (60 < ov[0] < ov[1] < 75 and 4.5 < out[0] < out[1] < 5.5
            and .48 < led[0] and .30 < dmx[0] and .7 + led[1] + dmx[1] < 2):
        raise SystemExit('Revoir les marges statiques H1')


if __name__ == '__main__':
    main()
