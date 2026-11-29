"""Serves the web build (build/web) at /play/ beside a parlor of your own, for trying Play out before a parlor
serves it. Every other path under /play/ goes to the parlor's Play extension as it is: the WebSocket (/play/ws),
the session cookie (/play/session), notifications (/play/push) and the color presets. The browser opens this
server, which keeps the Host and Origin it was sent, so the Play extension sees one site.
    python3 tools/serve.py --parlor 127.0.0.1:6513 --port 8000
then open http://127.0.0.1:8000/play/. --classic gives the classic pages' address for the page's links, and --terms the address of the terms and privacy page."""
import argparse
import os
import socket
import threading

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WEB = os.path.join(ROOT, "build", "web")
TYPES = {"html": "text/html; charset=utf-8", "js": "text/javascript; charset=utf-8", "css": "text/css; charset=utf-8",
         "wasm": "application/wasm", "svg": "image/svg+xml", "png": "image/png", "webmanifest": "application/manifest+json"}
OURS = {"", "index.html", "play.js", "play.wasm", "play.css", "sw.js", "manifest.webmanifest", "icon.svg", "icon-180.png",
        "icon-192.png", "icon-512.png"}


def read_head(conn):
    data = b""
    while b"\r\n\r\n" not in data:
        got = conn.recv(65536)
        if not got:
            return None, b""
        data += got
        if len(data) > 65536:
            return None, b""
    head, rest = data.split(b"\r\n\r\n", 1)
    return head + b"\r\n\r\n", rest


def pump(a, b):
    try:
        while True:
            got = a.recv(65536)
            if not got:
                break
            b.sendall(got)
    except OSError:
        pass
    for s in (a, b):
        try:
            s.shutdown(socket.SHUT_RDWR)
        except OSError:
            pass


def serve_file(conn, name, classic, terms=""):
    path = os.path.join(WEB, name or "index.html")
    try:
        with open(path, "rb") as f:
            body = f.read()
    except OSError:
        conn.sendall(b"HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n")
        return
    if (name or "index.html") == "index.html" and (classic or terms):
        meta = b'<meta name="pn-classic" content="%s">' % classic.encode()
        if terms:
            meta += b'\n<meta name="pn-terms" content="%s">' % terms.encode()
        body = body.replace(b'<meta name="pn-classic" content="">', meta)
    kind = TYPES.get((name or "index.html").rsplit(".", 1)[-1], "application/octet-stream")
    conn.sendall(("HTTP/1.1 200 OK\r\nContent-Type: %s\r\nContent-Length: %d\r\nCache-Control: no-cache\r\n"
                  "Connection: close\r\n\r\n" % (kind, len(body))).encode() + body)


def handle(conn, parlor, classic, terms=""):
    try:
        head, rest = read_head(conn)
        if not head:
            return
        line = head.split(b"\r\n", 1)[0].decode("latin-1")
        parts = line.split(" ")
        path = parts[1].split("?", 1)[0] if len(parts) > 1 else "/"
        if path in ("/", "/play"):
            conn.sendall(b"HTTP/1.1 302 Found\r\nLocation: /play/\r\nContent-Length: 0\r\nConnection: close\r\n\r\n")
            return
        name = path[len("/play/"):] if path.startswith("/play/") else None
        if parts[0] in ("GET", "HEAD") and name in OURS:
            serve_file(conn, name, classic, terms)
            return
        up = socket.create_connection(parlor, timeout=10)
        up.settimeout(None)
        up.sendall(head + rest)
        t = threading.Thread(target=pump, args=(up, conn), daemon=True)
        t.start()
        pump(conn, up)
        t.join()
    except OSError:
        pass
    finally:
        conn.close()


def main():
    ap = argparse.ArgumentParser(prog="tools/serve.py")
    ap.add_argument("--parlor", default="127.0.0.1:6513", help="the parlor's Play extension, host:port")
    ap.add_argument("--port", type=int, default=8000)
    ap.add_argument("--host", default="127.0.0.1")
    ap.add_argument("--classic", default="", help="the classic pages' address, such as http://127.0.0.1:6500/")
    ap.add_argument("--terms", default="", help="the address of the site's terms and privacy page")
    a = ap.parse_args()
    host, _, port = a.parlor.rpartition(":")
    s = socket.socket()
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    s.bind((a.host, a.port))
    s.listen(64)
    print("Play on http://%s:%d/play/, with the parlor at %s" % (a.host, a.port, a.parlor), flush=True)
    while True:
        c, _ = s.accept()
        threading.Thread(target=handle, args=(c, (host, int(port)), a.classic, a.terms), daemon=True).start()


if __name__ == "__main__":
    main()
