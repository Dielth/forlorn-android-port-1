"""Paquete FLPK1 para Android (texturas y plists NO sueltos en el APK).

HONESTIDAD: esto es ofuscacion contra extraccion casual, NO seguridad. Cualquier dato que el
dispositivo pueda cargar puede extraerse. La clave/semilla va en el motor.

Formato (little endian):
  cabecera 32 B : 'FLPK' | u32 version=1 | u32 count | u64 index_offset | u64 index_size | u32 crc32(cabecera[0:28])
  datos         : por archivo, bytes XOR keystream(seed ^ file_index_mix)
  indice        : (XOR keystream(seed)) por entrada:
                  u16 name_len | name utf-8 | u64 offset | u64 size | u32 crc32(plano)
Keystream: xorshift64* con estado inicial S (S=0 -> 0x9E3779B97F4A7C15):
  x ^= x>>12; x ^= x<<25; x ^= x>>27; out = (x * 0x2545F4914F6CDD1D) mod 2^64 ; bytes LE de out, 8 por paso.
  Archivo i: S = SEED ^ ((i+1) * 0x9E3779B97F4A7C15 mod 2^64).   Indice: S = SEED.
"""
import struct
import zlib

import numpy as np

MASK = (1 << 64) - 1
SEED = 0xF0121042A5C3D7E9      # constante de build; el motor usa la misma
_MUL = 0x2545F4914F6CDD1D


def keystream(state, n):
    """n bytes del keystream (vectorizado por bloques de 8 bytes; la recurrencia es secuencial)."""
    if state == 0:
        state = 0x9E3779B97F4A7C15
    words = (n + 7) // 8
    out = np.empty(words, np.uint64)
    x = state
    for i in range(words):
        x ^= x >> 12
        x ^= (x << 25) & MASK
        x ^= x >> 27
        out[i] = (x * _MUL) & MASK
    return out.astype('<u8').tobytes()[:n]


def xor(data, state):
    ks = np.frombuffer(keystream(state, len(data)), np.uint8)
    return (np.frombuffer(data, np.uint8) ^ ks).tobytes()


def file_state(i):
    return (SEED ^ (((i + 1) * 0x9E3779B97F4A7C15) & MASK)) & MASK


def build(files, out_path):
    """files: lista ordenada de (nombre_relativo, bytes). Devuelve dict con totales."""
    body = bytearray()
    entries = []
    base = 32
    for i, (name, data) in enumerate(files):
        off = base + len(body)
        body += xor(data, file_state(i))
        entries.append((name, off, len(data), zlib.crc32(data) & 0xFFFFFFFF))
    idx = bytearray()
    for name, off, size, crc in entries:
        nb = name.encode('utf-8')
        idx += struct.pack('<H', len(nb)) + nb + struct.pack('<QQI', off, size, crc)
    index_off = base + len(body)
    head = struct.pack('<4sIIQQ', b'FLPK', 1, len(entries), index_off, len(idx))
    head += struct.pack('<I', zlib.crc32(head) & 0xFFFFFFFF)
    with open(out_path, 'wb') as f:
        f.write(head)
        f.write(bytes(body))
        f.write(xor(bytes(idx), SEED))
    return dict(count=len(entries), bytes=32 + len(body) + len(idx))


def read_all(path):
    """Lector de referencia (el motor C++ reimplementara esto). Devuelve {nombre: bytes}. Verifica CRC."""
    raw = open(path, 'rb').read()
    magic, ver, count, ioff, isz = struct.unpack('<4sIIQQ', raw[:28])
    if magic != b'FLPK' or ver != 1:
        raise ValueError('pak invalido')
    if struct.unpack('<I', raw[28:32])[0] != (zlib.crc32(raw[:28]) & 0xFFFFFFFF):
        raise ValueError('cabecera corrupta')
    idx = xor(raw[ioff:ioff + isz], SEED)
    pos = 0
    out = {}
    for i in range(count):
        (nl,) = struct.unpack('<H', idx[pos:pos + 2]); pos += 2
        name = idx[pos:pos + nl].decode('utf-8'); pos += nl
        off, size, crc = struct.unpack('<QQI', idx[pos:pos + 20]); pos += 20
        data = xor(raw[off:off + size], file_state(i))
        if (zlib.crc32(data) & 0xFFFFFFFF) != crc:
            raise ValueError('CRC incorrecto: ' + name)
        out[name] = data
    return out
