"""Gathers the release files from build/web into build/release, with their SHA-256 sums in SHA256SUMS: the
WebAssembly (play.wasm), its JavaScript (play.js), the page around them (index.html, play.css), the service worker
for notifications (sw.js), and the manifest and icons for the Home Screen. A server serves these files as they
are."""
import hashlib
import os
import shutil

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FILES = ["play.wasm", "play.js", "index.html", "play.css", "sw.js", "manifest.webmanifest", "icon.svg", "icon-180.png",
         "icon-192.png", "icon-512.png"]


def main():
    src, out = os.path.join(ROOT, "build", "web"), os.path.join(ROOT, "build", "release")
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out)
    sums = []
    for name in FILES:
        shutil.copy2(os.path.join(src, name), os.path.join(out, name))
        with open(os.path.join(out, name), "rb") as f:
            sums.append("%s  %s" % (hashlib.sha256(f.read()).hexdigest(), name))
    with open(os.path.join(out, "SHA256SUMS"), "w") as f:
        f.write("\n".join(sums) + "\n")
    print("\n".join(sums))


if __name__ == "__main__":
    main()
