# Builds the Stitch break sounds (cues radio_break, lure_break in
# Game/Content/BabyDoll/Config/AudioCues.json) from Kenney Impact Sounds 1.0
# (CC0, Intermediate/AudioSources/Impact/) and the project's own radio static.
# Standard library only; ConvertSound.exe decodes and resamples.
#
#   python -I Tools/AssetPipeline/MakeBreakSounds.py
#
# To retune: edit LAYERS (source, delay s, gain, length s, fade-out s) and run
# again. To swap a sound without rebuilding, point the cue at another wav.
import array, json, os, subprocess, sys, tempfile, wave

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
KENNEY = os.path.join(ROOT, 'Intermediate', 'AudioSources', 'Impact', 'Audio')
CONVERT = os.path.join(ROOT, 'Intermediate', 'AudioSources', 'ConvertSound.exe')
STATIC = os.path.join(ROOT, 'Game', 'Content', 'BabyDoll', 'Audio', 'Prototype', 'RadioStatic.wav')
OUT = os.path.join(ROOT, 'Game', 'Content', 'BabyDoll', 'Audio', 'Horror')
RATE = 48000
PEAK = 0.7  # about -3 dBFS, near the existing table_fracture level

# Radio: a plastic shell cracks (plate), the tuning glass chips, the speaker
# gives a last burst of static.
# Lure doll: a light plastic toy crack with a dull knock.
LAYERS = {
    'radio_break': [
        [('impactPlate_heavy_{n}.ogg', 0.0, 1.0, None, 0.0),
         ('impactGlass_light_{n}.ogg', 0.03, 0.45, None, 0.0),
         ('static', 0.01, 0.35, 0.32, 0.25)]
        for n in ('000', '001', '002')],
    'lure_break': [
        [('impactPlate_light_{n}.ogg', 0.0, 1.0, None, 0.0),
         ('impactGeneric_light_{n}.ogg', 0.015, 0.6, None, 0.0)]
        for n in ('000', '001', '002')],
}


def decode(path, tmp):
    out = os.path.join(tmp, os.path.basename(path) + '.wav')
    # input output start duration rate targetPeak(0 = keep level)
    args = [CONVERT, path, out, '0', '60', str(RATE), '0']
    if subprocess.run(args).returncode != 0:
        sys.exit('ConvertSound failed: ' + path)
    with wave.open(out) as w:
        assert w.getsampwidth() == 2 and w.getnchannels() == 1 and w.getframerate() == RATE
        data = array.array('h', w.readframes(w.getnframes()))
    return [v / 32768.0 for v in data]


def build(name, index, layers, tmp, record):
    mix = []
    sources = []
    for source, delay, gain, length, fade in layers:
        path = STATIC if source == 'static' else os.path.join(KENNEY, source.format(n=f'{index:03d}'))
        samples = decode(path, tmp)
        if length:
            samples = samples[:int(length * RATE)]
        fadeFrames = int(fade * RATE)
        start = int(delay * RATE)
        if len(mix) < start + len(samples):
            mix.extend([0.0] * (start + len(samples) - len(mix)))
        for k, v in enumerate(samples):
            f = 1.0
            if fadeFrames and k > len(samples) - fadeFrames:
                f = (len(samples) - k) / fadeFrames
            mix[start + k] += v * gain * f
        sources.append({'file': os.path.relpath(path, ROOT).replace('\\', '/'),
                        'delaySeconds': delay, 'gain': gain, 'lengthSeconds': length,
                        'fadeOutSeconds': fade,
                        'license': 'project asset' if source == 'static' else 'CC0 (Kenney Impact Sounds 1.0)'})
    peak = max(abs(v) for v in mix) or 1.0
    scale = PEAK / peak
    tail = int(0.005 * RATE)  # 5 ms fade so the file never clicks
    frames = bytearray()
    for k, v in enumerate(mix):
        if k > len(mix) - tail:
            v *= (len(mix) - k) / tail
        s = max(-8388607, min(8388607, int(v * scale * 8388607)))
        frames += s.to_bytes(3, 'little', signed=True)
    file = f'{name}_{index + 1}.wav'
    with wave.open(os.path.join(OUT, file), 'wb') as w:
        w.setnchannels(1)
        w.setsampwidth(3)
        w.setframerate(RATE)
        w.writeframes(bytes(frames))
    record.append({'file': file, 'durationSeconds': round(len(mix) / RATE, 3),
                   'sampleRate': RATE, 'bits': 24, 'channels': 1, 'peak': PEAK, 'sources': sources})
    print(file, round(len(mix) / RATE, 2), 's')


def main():
    record = []
    with tempfile.TemporaryDirectory() as tmp:
        for name, variants in LAYERS.items():
            for index, layers in enumerate(variants):
                build(name, index, layers, tmp, record)
    with open(os.path.join(OUT, 'BreakSounds.json'), 'w', encoding='utf-8') as f:
        json.dump({'tool': 'Tools/AssetPipeline/MakeBreakSounds.py',
                   'kenney': 'https://kenney.nl/assets/impact-sounds (CC0 1.0, zip sha256 029d734af1582474edf3a694d1b0cebc97c1c152f2f39fa34d4c2bafc5de77f8)',
                   'files': record}, f, ensure_ascii=False, indent=2)


if __name__ == '__main__':
    main()
