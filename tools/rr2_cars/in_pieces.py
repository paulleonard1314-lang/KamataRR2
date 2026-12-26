"""Real-ESRGAN's x4plus as two networks (network.py with a third file), for less memory: its last layers work at twice and four times the picture's size, where a 512 picture takes 3 to 4 GB at once.

The body (nine tenths of the work) sees the whole picture, as it looks far around every texel. The end looks less than two texels around, so it is given what the body made in squares with
`AROUND` more on each side, and what it draws is what it draws of the whole."""
import numpy as np

SQUARE, AROUND = 64, 4


class InPieces:
    """In a session's place: `run(None, {"in": 1 x 3 x h x w})`."""
    def __init__(self, body, end):
        self.body, self.end = body, end

    def run(self, _, given):
        seen, = self.body.run(None, given)
        h, w = seen.shape[2:]
        out = np.empty((1, 3, 4 * h, 4 * w), np.float32)
        for top in range(0, h, SQUARE):
            for left in range(0, w, SQUARE):
                y, x = max(0, top - AROUND), max(0, left - AROUND)
                drawn, = self.end.run(None, {"seen": seen[:, :, y:top + SQUARE + AROUND, x:left + SQUARE + AROUND]})
                piece = drawn[:, :, 4 * (top - y):4 * (top - y + SQUARE), 4 * (left - x):4 * (left - x + SQUARE)]
                out[:, :, 4 * top:4 * (top + SQUARE), 4 * left:4 * (left + SQUARE)] = piece
        return [out]
