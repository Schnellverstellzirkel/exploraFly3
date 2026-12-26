"""Count bytes for bit-exact alternative encodings on locally generated traces.
The independent reader also compares decoded channel and checkpoint words with
--pair reference.eft candidate.eft. Use on known test files only.
"""
import argparse
import pathlib
import struct

MASK64 = (1 << 64) - 1
CHECKPOINT = 1 << 46
STATE_BYTES = {1: 320, 2: 328, 3: 376}


def records(data):
    magic, count, size, _check = struct.unpack_from('<QIIQ', data)
    version = (magic >> 24) & 255
    assert magic & 0xFFFFFF == 0x544645 and version in (1, 2, 3)
    state_bytes = STATE_BYTES[version]
    assert len(data) == 24 + size + state_bytes
    pos = 24
    for _ in range(count + 1):
        begin = pos
        mask = struct.unpack_from('<H', data, pos)[0]
        pos += 2
        if mask & 0x8000:
            mask = (mask & 0x7FFF) | struct.unpack_from('<I', data, pos)[0] << 15
            pos += 4
        if mask >= CHECKPOINT:
            tick = struct.unpack_from('<Q', data, pos)[0]
            values = list(struct.unpack_from('<46Q', data, pos + 8))
            history = [[0] * 46 for _ in range(3)]
            pos += 8 + 46 * 8
            state = data[pos:pos + state_bytes]
            pos += state_bytes
            if version >= 2 and mask == CHECKPOINT + 1:
                pos += state_bytes
            yield tuple(values), (tick, state), pos - begin, []
            continue

        fixed = pos - begin
        widths = pos
        if version >= 2:
            pos += (mask.bit_count() + 1) // 2
        changes = []
        while mask:
            i = (mask & -mask).bit_length() - 1
            mask &= mask - 1
            before = values[i]
            if version >= 2:
                k = len(changes)
                digit = (data[widths + k // 2] >> (4 * (k % 2))) & 15
                n = digit - 8 if digit > 8 else digit
                raw = int.from_bytes(data[pos:pos + n], 'little')
                pos += n
                delta = (raw >> 1) ^ -(raw & 1)
                if digit <= 8:
                    delta += sum(row[i] for row in history)
                value = (before + delta) & MASK64
                d = delta
                for row in history:
                    d, row[i] = (d - row[i]) & MASK64, d & MASK64
            else:
                value = struct.unpack_from('<Q', data, pos)[0]
                pos += 8
            values[i] = value
            changes.append((i, before, value))
        yield tuple(values), None, fixed, changes
    assert pos == 24 + size


def compare(path):
    data = pathlib.Path(path).read_bytes()
    count = struct.unpack_from('<I', data, 8)[0]
    constants = 24 + STATE_BYTES[data[3]]
    methods = ('verbatim', 'prior xor', 'delta 1', 'delta 2', 'delta 3', 'delta 4', 'adaptive 1/4')
    estimates = [0] * len(methods)
    channels = [0] * 46
    for _, state, fixed, changes in records(data):
        constants += fixed
        if state is not None:
            history = [[0] * 46 for _ in range(4)]
            continue
        n = len(changes)
        estimates[0] += 8 * n
        for kind in range(1, len(methods)):
            estimates[kind] += (n + 1) // 2
        for i, before, value in changes:
            channels[i] += 1
            residual = (value - before) & MASK64
            lengths = [8, ((value ^ before).bit_length() + 7) // 8]
            for row in history:
                signed = ((residual << 1) ^ -(residual >> 63)) & MASK64
                lengths.append((signed.bit_length() + 7) // 8)
                residual, row[i] = (residual - row[i]) & MASK64, residual
            lengths.append(min(lengths[2], lengths[5]))
            for kind in range(1, len(methods)):
                estimates[kind] += lengths[kind]
    assert constants + (estimates[0] if data[3] == 1 else estimates[-1]) == len(data)
    ticks = max(count, 1)
    print(f'{path} {count} ticks, {sum(channels)} changes, fixed {constants / ticks:.2f} B/tick')
    for i, method in enumerate(methods):
        b = constants + estimates[i]
        print(f'{method:12} {b / ticks:6.2f} B/tick {b / (constants + estimates[0]):6.1%} of raw sparse')


def pair(a, b):
    left, right = pathlib.Path(a).read_bytes(), pathlib.Path(b).read_bytes()
    common = min(STATE_BYTES[left[3]], STATE_BYTES[right[3]])
    def comparable(record):
        values, state = record[:2]
        return values, (state[0], state[1][:common]) if state else None
    for i, (x, y) in enumerate(zip(records(left), records(right), strict=True)):
        if comparable(x) != comparable(y):
            raise RuntimeError(f'Input or checkpoint mismatch at index {i}')
    def tail(data):
        pos = len(data) - STATE_BYTES[data[3]]
        return data[pos:pos + common]
    assert tail(left) == tail(right)
    print(f'{a} and {b} agree on shared channels, checkpoints and tail ({common} state bytes)')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('paths', nargs='*')
    parser.add_argument('--pair', nargs=2)
    args = parser.parse_args()
    for path in args.paths:
        compare(path)
    if args.pair:
        pair(*args.pair)
