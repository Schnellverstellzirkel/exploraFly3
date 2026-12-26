"""Station supports from orthographic three-views. No extrapolation under clutter."""
import numpy as np

# In metres along the game's longitudinal coordinate. Width is the full plan
# extent at the nearest station, top and bottom are image ordinates in side view.
# None means that a wing, store, fairing, annotation or open hood obscures a cut.
# The separate span and length scales keep page stretch out of the half-width.
# Columns are in reverse flight order for the monotone scan-conversion routine.
YS = np.array([-4., -3.55, -2.65, -2., -1.58, -.81, -.17, .06, .76, 1.35,
               1.88, 2.52, 3.04, 3.68])
N = None
DRAWINGS = {
    # side-view length px, wing span px, shaft ordinate px, fin tip ordinate px,
    # full body width px, upper contour ordinate px, lower contour ordinate px
    'Continalux': (851, 900, 706, 493,
        [N, N, 72, N, N, N, 89.5, N, 96, N, N, N, N, N],
        [655.5, 650.5, 638.5, 631.5, 628.5, 606.5, 591.5, 590, 609.5, 629.5,
         633, 639, 644.5, 653],
        [749.5, 750.5, 752.5, 753.5, 753.5, N, N, N, N, N, 762.5, 761.5, 760, 759.5]),
    'AN97': (397, 420, 353, 251,
        [24, N, 32, 37, 38, 41.5, N, 43, 44.5, 45.5, 45, 44, N, 42],
        [N, 326, 321, N, N, 304, 300, 300, 310.5, 317, 319, N, 324, N],
        [369, 370, 371.5, 372, 372.5, N, N, N, N, 374.5, 373.5, 374, 373.5, 372.5]),
    'AE98': (627, 647, 486, 333,
        [34.5, 39.5, 47, 52.5, 55.5, 59, 63, 64, 67, N, N, 64, 64, 64.5],
        [453, 449.5, N, 438, 435.5, 422, 412, 411, 427, 436, 438, 442, 445, 450],
        [510.5, 512.5, 515, N, N, N, N, N, N, 523, N, 522.5, 522.5, 520.5]),
    'AP52': (382, 403, 619, 529,
        [24, 26, 30, N, N, N, N, N, N, N, N, 44, 44, 43],
        [601, 599, 594, 591, 588, 578, 572, N, 580, 587, 589, 591, 594, 597],
        [640, 641, 642, 642, 642, N, N, N, N, 643, 643, 643, 642, 641]),
}


def references():
    for name, (length, span, z0, ztop, width, top, bottom) in DRAWINGS.items():
        # One dataset references the earlier 42 ft length rather than 42 ft 3 in.
        metres = (42. if name == 'AP52' else 42.25) * .3048 / length
        extent = np.vstack([np.array(width, float)*.5*44*.3048/span,
                            (z0 - np.array(top, float))*metres,
                            (z0 - np.array(bottom, float))*metres])
        yield name, extent, (z0-ztop)*metres


def sections(mesh):
    plan = mesh.xyz[:, [1, 0]].copy(order='C')
    side = mesh.xyz[:, [1, 2]].copy(order='C')
    measured = np.vstack([
        mesh.at(plan, 'body', 'b', YS),
        mesh.at(side, 'hull', 'b', YS),
        mesh.at(side, 'body', 't', YS),
    ])
    fin = mesh.at(side, 'fin', 'b')
    drawings = list(references())
    labels, bounds, tips = zip(*drawings)
    samples = np.stack(bounds)
    typical = np.ma.median(np.ma.masked_invalid(samples), axis=0).filled(np.nan)
    print('Fin height above shaft, m')
    print(f'  mesh {fin:.3f}', ' '.join(f'{name} {z:.3f}' for name, z in zip(labels, tips)))
    print('Station      Mesh (m)        Drawing median (m)     Mesh minus median (cm)    counts')
    print('    +y    |x|   zHi    zLo      |x|   zHi    zLo       |x|   zHi    zLo       |x| zHi zLo')
    for j, y in enumerate(YS):
        vals = [*measured[:, j], *typical[:, j], *((measured-typical)[:, j]*100)]
        counts = np.isfinite(samples[:, :, j]).sum(axis=0)
        print(f'{y:6.2f}' + (' %6.3f'*3 + '  ' + ' %6.3f'*3 + '  ' + ' %6.1f'*3) % tuple(vals)
              + '     ' + ' '.join(f'{n:3d}' for n in counts))
    return measured, samples, np.array(tips)
