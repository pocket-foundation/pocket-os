#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Runs the daemons for scripts/test-companion.sh and carries its connections.

Works through one stdin/stdout pipe, so the test itself can run on a Mac while
the daemons run in the Linux build container. Frames: id (u32), kind (1 byte),
length (u32), data. In: T open tcp port, U open unix socket, D data, E end of
sending, H hold / G go on (nobody takes the data), C close, S start a program (JSON), F read a file, K signal a program (JSON). Out: O
opened, D, C, P program started (pid), X program ended. When the pipe closes,
everything it started is stopped.
"""
import asyncio, json, os, signal, struct, sys

procs, conns, held = {}, {}, {}
HEAD = struct.Struct(">IcI")


def out(i, kind, data=b""):
    sys.stdout.buffer.write(HEAD.pack(i, kind, len(data)) + data)
    sys.stdout.buffer.flush()


async def pump(i, r):
    try:
        while True:
            if i in held:
                await held[i].wait()
            d = await r.read(65536)
            if not d:
                break
            out(i, b"D", d)
    except OSError:
        pass
    out(i, b"C")


async def connect(i, kind, where):
    try:
        r, w = await (asyncio.open_connection("127.0.0.1", int(where)) if kind == b"T" else asyncio.open_unix_connection(where))
    except OSError:
        out(i, b"C")
        return None
    out(i, b"O")
    asyncio.ensure_future(pump(i, r))
    return w


async def program(i, spec):
    log = open(spec["log"], "ab")
    p = await asyncio.create_subprocess_exec(*spec["args"], env={**os.environ, **spec["env"]}, stdin=asyncio.subprocess.DEVNULL, stdout=log, stderr=log)
    procs[i] = p
    out(i, b"P", str(p.pid).encode())
    code = await p.wait()
    del procs[i]
    out(i, b"X", str(code).encode())


async def main():
    loop = asyncio.get_running_loop()
    r = asyncio.StreamReader(limit=1 << 22)
    await loop.connect_read_pipe(lambda: asyncio.StreamReaderProtocol(r), sys.stdin.buffer)
    try:
        while True:
            i, kind, n = HEAD.unpack(await r.readexactly(HEAD.size))
            d = await r.readexactly(n) if n else b""
            if kind in b"TU":
                w = await connect(i, kind, d.decode())
                if w:
                    conns[i] = w
            elif kind == b"D" and i in conns:
                if not conns[i].is_closing():
                    conns[i].write(d)
            elif kind == b"H":  # the reader there is full: leave it in the socket
                held[i] = asyncio.Event()
            elif kind == b"G" and i in held:
                held.pop(i).set()
            elif kind == b"E" and i in conns:
                if conns[i].can_write_eof():
                    conns[i].write_eof()
            elif kind == b"C" and i in conns:
                conns.pop(i).close()
                if i in held:
                    held.pop(i).set()
            elif kind == b"F":
                with open(d, "rb") as f:
                    out(i, b"D", f.read())
                out(i, b"C")
            elif kind == b"S":
                asyncio.ensure_future(program(i, json.loads(d)))
            elif kind == b"K":
                k = json.loads(d)
                if k["proc"] in procs:
                    procs[k["proc"]].send_signal(getattr(signal, k["sig"]))
    except asyncio.IncompleteReadError:
        pass
    for p in list(procs.values()):
        try:
            p.send_signal(signal.SIGCONT)
            p.terminate()
            await asyncio.wait_for(p.wait(), 3)
        except (ProcessLookupError, asyncio.TimeoutError):
            p.kill()


asyncio.run(main())
