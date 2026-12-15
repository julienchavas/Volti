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


def low_line(vin, load, target, vf=.8, resistance=.12, eta=.85):
    """Sensibilité au décrochage. Courant demandé à la consigne haute."""
    v = vin - vf
    current = (v - sqrt(v*v - 4*resistance*target*load/eta))/(2*resistance)
    buck_in = v - resistance*current
    # tON max typique et tOFF min au coin haut en µs, R à titre exploratoire.
    duty = 5 / (5 + .300)
    ceiling = duty * buck_in - load * (.303 + .065)
    return current, buck_in, ceiling


def main():
    ov = divider(2_540_000, 20_000, .4925, .5075, leakage=10e-9)
    uv = divider(2_000_000, 249_000, .4925, .5075 + .032, leakage=10e-9)
    out = divider(100_000, 25_500, .985, 1.015)
    led, dmx = tps2553(47.5), tps2553(68.1)
    for name, pair in [('OV montée V', ov), ('UV chute min / reprise max V', uv),
                       ('Buck V', out), ('LED A', led), ('DMX A', dmx)]:
        print(f'{name}  {pair[0]:.3f} .. {pair[1]:.3f}')
    print(f'Ponts à 60 V  {60e6 * (1/2560000 + 1/2249000):.1f} µA')
    print(f'RT pour 400 kHz  {30970 * 400**-1.027:.2f} kΩ')
    print(f'Charge à la limite des deux sorties  {.7 + led[1] + dmx[1]:.3f} A')
    for vin, load in [(6, .7), (7, 1.6), (7, .7 + led[1] + dmx[1]),
                      (12, 1.6), (24, 1.6), (54.6, 1.6), (58.8, 1.6), (60, 1.6)]:
        current, buck_in, ceiling = low_line(vin, load, out[1])
        print(f'{vin:4.1f} V, {load:.3f} A sortie  entrée {current:.3f} A, '
              f'diode {.8*current:.3f} W, VIN buck {buck_in:.3f} V, '
              f'sortie estimée à consigne haute {min(ceiling, out[1]):.3f} V')
    for vf in (.8, 1.0):
        for vin, load, minimum in [(6, .7, 4.30 + .10), (7, 1.6, out[1])]:
            _, buck_in, ceiling = low_line(vin, load, out[1], vf=vf)
            print(f'Vf {vf:.1f} V à {vin} V  marge UV {vin-vf-uv[1]:+.3f} V, '
                  f'marge sortie {ceiling-minimum:+.3f} V')
    for vin, load, minimum in [(6, .7, 4.40), (7, 1.6, out[1])]:
        _, _, ceiling = low_line(vin, load, out[1], vf=0, resistance=.16)
        print(f'Protection active hypothétique à {vin} V  marge {ceiling-minimum:+.3f} V')
    for amps in (2, 5, 10):
        print(f'Ampli {amps} A  pertes à 20 mΩ {amps**2*.020:.2f} W, '
              f'R totale pour 1 W {1000/amps**2:.1f} mΩ')
    for cap in (.001, .0047):
        print(f'Ampli {cap*1e6:.0f} µF à 60 V  énergie {cap*60**2/2:.2f} J, '
              f'précharge idéale à 2 A {1000*cap*60/2:.0f} ms')
    for inductance, freq in [(15e-6, 400e3), (12e-6, 320e3)]:
        ripple = out[1] * (1 - out[1]/75)/(inductance*freq)
        print(f'Ondulation à 75 V  {ripple:.3f} A, crête à 1,6 A  {1.6+ripple/2:.3f} A')
    if not (6 - .8 > uv[1] and low_line(6, .7, out[1])[2] > 4.40
            and low_line(7, 1.6, out[1])[2] > out[1]
            and 60 < ov[0] < ov[1] < 75 and 4.5 < out[0] < out[1] < 5.5
            and .48 < led[0] and .30 < dmx[0] and .7 + led[1] + dmx[1] < 2):
        raise SystemExit('Revoir les marges statiques H1')


if __name__ == '__main__':
    main()
