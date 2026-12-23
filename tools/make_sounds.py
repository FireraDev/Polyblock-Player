"""Render original mono PCM cues with no input samples. Run with Python 3."""
from math import cos, exp, sin, tau, sqrt
from pathlib import Path
from random import Random
import struct
import wave

ROOT = Path(__file__).resolve().parents[1] / 'assets'
RATE = 22050


def save(name, frames):
    with wave.open(str(ROOT / name), "wb") as out:
        out.setparams((1, 2, RATE, 0, "NONE", ""))
        out.writeframes(struct.pack(f"<{len(frames)}h", *map(round, frames)))


def scale(signal, peak):
    gain = peak / max(map(abs, signal))
    return [x * gain for x in signal]


def puff():
    # Moving air resonances over a brief low pressure pulse.
    rng = Random(713)
    modes = [(0.0j, width, offset, gain) for width, offset, gain in
             [(55, 0, 1), (98, -120, .45), (180, 330, .32), (380, 1200, .17), (650, 2900, .095)]]
    result = []
    for i in range(6174):
        t = i / RATE
        center = 590 + 270 * exp(-45*t) + 80 * sin(tau*8*t)
        noise = rng.gauss(0, 1)
        air = 0
        for j, (state, width, offset, gain) in enumerate(modes):
            decay = exp(-tau * width / RATE)
            phase = tau * (center + offset) / RATE
            state = state * decay * complex(cos(phase), sin(phase)) + noise * sqrt(1-decay**2)
            modes[j] = state, width, offset, gain
            air += state.imag * gain
        body = exp(-((t-.051)/.018)**2)
        tail = .08 * exp(-abs(t-.065)*25)
        pulse = 1.18 * sin(tau*54*t) * exp(-((t-.059)/.013)**2)
        result.append((air*(body+tail) + pulse) * min(1, t*180, (.28-t)*70))
    return scale(result, 6100)


def texture(rng, count, hz, width):
    """Resonant noise with a two-pole rolloff on either side of the center."""
    phase = tau*hz/RATE
    pole = exp(-tau*width/RATE)*complex(cos(phase), sin(phase))
    x = y = 0j
    out = []
    for i in range(-1200, count):
        x = pole*x + rng.gauss(0, 1)
        y = pole*y + x
        if i >= 0:
            out.append(y.real)
    return out


def shape(signal, points, window):
    # Interpolate RMS targets smoothly, keeping the sound's natural fine structure.
    result = [0.] * len(signal)
    energy = [0.]
    for x in signal:
        energy.append(energy[-1]+x*x)
    for (start, a), (end, b) in zip(points, points[1:]):
        left, right = round(start*RATE/1000), round(end*RATE/1000)
        for i in range(left, min(right, len(signal))):
            u = (i-left)/(right-left)
            lo, hi = max(0, i-window), min(len(signal), i+window)
            level = sqrt((energy[hi]-energy[lo])/(hi-lo))
            result[i] = signal[i]*(a+(b-a)*u)/max(.00001, level)
    return result


def taps():
    rng = Random(281)
    frames = []
    room = Random(390)
    # Main contact, toe delay, low body, wood resonance, click and toe levels.
    for length, start, toe, bass, mid, snap, second, air in [
        (6712, 5, 83, 97, 105, 275, 17, 14),
        (8096, 5, 71, 450, 280, 365, 104, 11),
        (7200, 11, 64, 550, 408, 367, 325, 32),
        (7131, 5, 76, 404, 169, 212, 355, 25),
    ]:
        step = [0.]*length
        def layer(hz, width, volume, offset, env):
            sig = texture(rng, length, hz, width)
            part = shape(sig, [(offset+t, volume*v) for t,v in env], 55)
            for i, v in enumerate(part):
                step[i] += v
        layer(235, 90, bass, start, [(0,0),(.6,1),(4,1),(7,.5),(16,.22),(34,.09),(60,0)])
        layer(535, 200, mid, start, [(0,0),(.35,1),(3,.85),(6,.24),(13,.12),(22,0)])
        layer(1080, 440, snap*.95, start, [(0,0),(.18,1.5),(2,.65),(6,.08),(16,0)])
        layer(2050, 710, snap*.81, start, [(0,0),(.3,1.45),(1.4,.73),(4,.06),(14,0)])
        layer(4600, 2400, air, 0, [(0,0),(2,1.4),(15,.58),(44,.4),(75,.15),(104,0)])
        layer(1200, 800, air, 0, [(0,0),(1,1.4),(30,.3),(49,.9),(73,.2),(122,0)])
        layer(260, 125, second, toe, [(-1,0),(1,1),(5,.77),(10,.22),(19,0)])
        layer(810, 300, second, toe, [(-1,0),(.6,.57),(3,.28),(9,0)])
        layer(2780, 1650, second, toe, [(-1,0),(0,.25),(2,.07),(6,0)])
        if not frames:
            # The hard edge is a sub-millisecond impulse.
            for j in range(34):
                step[110+j] += 2220*exp(-j/7.3)*cos(j*1.48)
        else:
            click = 116 if start == 11 else (139 if bass > 420 else 45)
            layer(6900, 1950, click*.68, start, [(0,0),(.3,1.5),(1.6,.56),(4,0)])
        # Low-level room decay and the small shuffle before the last footfall.
        decay = [(0,0),(6,17),(38,6),(85,9),(119,6),(164,3),(285,0)]
        if start == 11:
            decay = [(0,0),(12,21),(50,17),(110,11),(172,4),(219,7),
                     (233,18),(244,7),(289,9),(320,15),(326,0)]
        for hz, width, gain in [(550,420,.8),(2650,1750,.54)]:
            tail = shape(texture(room,length,hz,width), decay, 100)
            step = [x+gain*y for x,y in zip(step,tail)]
        frames.extend(step)
    return frames


def impact():
    from math import tanh
    rng = Random(357)
    n = 4851
    core = []
    for i in range(n):
        t = i/RATE
        phase = tau*(78*t + 8.45*(1-exp(-33*t)) + .58*exp(-((t-.046)/.010)**2))
        core.append(sin(phase)+.26*sin(phase*2+.6))
    result = shape(core, [(0,0),(1,1970),(13,1710),(28,1580),(48,1200),
                          (58,1190),(68,390),(88,180),(119,0)], 145)
    times = [0,2,16,32,48,63,74,86,97,105,116,132,151,188,220]
    for hz, width, levels in [
        (132, 85, [0,410,420,690,970,760,500,410,620,120,380,180,70,17,0]),
        (493, 224, [0,1030,590,410,700,410,240,340,130,115,180,92,38,18,0]),
        (1050, 410, [0,590,340,245,570,530,230,340,165,140,190,96,40,8,0]),
        (2470, 960, [0,380,260,235,410,310,132,210,105,90,189,76,31,8,0]),
        (4620, 1320, [0,210,130,112,180,182,80,165,56,65,88,39,25,9,0]),
    ]:
        band = shape(texture(rng,n,hz,width), list(zip(times, levels)), 110)
        result = [a+b for a,b in zip(result,band)]
    return [6460*tanh(v/3100) for v in result]


if __name__ == "__main__":
    save("land.wav", impact())
    save("jump.wav", puff())
    save("walking.wav", taps())
