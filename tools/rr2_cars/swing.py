"""Opens a car's pop-up lamps as far as RR2 does: python swing.py <car.kmc> <RR2's Mdl.bin of the car> <car.kmc to write>

RR2 keeps the angle, in whole degrees, at +6 of the model's header (its program turns it into radians where it loads the hinge at +0x48). The game turns the lids by its own lamp turn, which for the base
model 4 (Solare) ends at 35 degrees, times the scale of the pack's hinge."""
import struct, sys
import kmc

SOLARE = 35.0


def swing(pack, model):
    degrees = struct.unpack_from('<h', model, 6)[0]
    if not pack['hinges'] or not 0 < degrees < 90:
        raise SystemExit('no pop-up lamps')
    pack['hinges'] = [h[:4] + (degrees / SOLARE,) + h[5:] for h in pack['hinges']]
    return degrees


if __name__ == '__main__':
    pack = kmc.read(sys.argv[1])
    print(swing(pack, open(sys.argv[2], 'rb').read()), 'degrees')
    kmc.write(pack, sys.argv[3])
