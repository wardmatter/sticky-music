"""Serve a temporary localhost copy of ESP Launchpad with the device picker unfiltered."""
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from tempfile import TemporaryDirectory
import re
import subprocess

BASE = 'https://espressif.github.io/esp-launchpad/'
CONFIG = 'https://raw.githubusercontent.com/wardmatter/sticky-music/main/launchpad.toml'

def fetch(path):
    return subprocess.check_output(['curl', '-fsSL', '--retry', '2', '--max-time', '30', BASE + path])

def main():
    with TemporaryDirectory() as folder:
        root = Path(folder)
        (root / 'assets').mkdir()
        (root / 'minimal-launchpad').mkdir()
        html = fetch('minimal-launchpad/').decode()
        (root / 'minimal-launchpad/index.html').write_text(html)
        count = 0
        for path in set(re.findall(r'\.\./(assets/[\w.-]+)', html)):
            body = fetch(path)
            if path.endswith('.js'):
                body, hits = re.subn(rb'navigator\.serial\.requestPort\(\{filters:\w+\}\)',
                                     b'navigator.serial.requestPort()', body)
                count += hits
                for logo in set(re.findall(rb'assets/logo-[\w.-]+\.png', body)):
                    (root / logo.decode()).write_bytes(fetch(logo.decode()))
            (root / path).write_bytes(body)
        if count != 1:
            raise RuntimeError('Launchpad changed. Review its serial picker before continuing.')
        handler = partial(SimpleHTTPRequestHandler, directory=folder)
        with ThreadingHTTPServer(('127.0.0.1', 0), handler) as server:
            url = f'http://127.0.0.1:{server.server_port}/minimal-launchpad/?flashConfigURL={CONFIG}'
            print(url, flush=True)
            subprocess.run(['open', '-a', 'Google Chrome', url], check=True)
            server.serve_forever()

if __name__ == '__main__':
    main()
