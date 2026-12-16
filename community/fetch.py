"""Fetch one pinned GitHub release profile. Never launch or install a download."""
import argparse
import json
import sys
from pathlib import Path
import tempfile
from urllib.parse import urlsplit
from urllib.request import HTTPRedirectHandler, Request, build_opener

if not __package__:
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from community.network import LAYOUT, PIN, check, new_directory, package


class ReleaseRedirect(HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        url = urlsplit(newurl)
        check(url.scheme == 'https' and url.netloc in {
            'github.com', 'release-assets.githubusercontent.com', 'objects.githubusercontent.com'
        }, 'unexpected release redirect')
        return super().redirect_request(req, fp, code, msg, headers, newurl)


def fetch(mode, dest, opener=None):
    check(mode in LAYOUT, 'choose one network profile')
    dest = new_directory(dest)
    opener = opener or build_opener(ReleaseRedirect())
    with tempfile.TemporaryDirectory(dir=dest.parent) as tmp:
        archives = Path(tmp)
        for role in LAYOUT[mode]:
            entry = PIN[role]
            name = entry['name']
            suffix = ('MiniYv/yt6801-for-macOS/releases/download/v1.0.13/' if role == 'wired'
                      else 'Arxusion/AirportMtkWlan/releases/download/v2.4.6/')
            check(name.isascii() and name.endswith('.zip') and
                  all(ch.isalnum() or ch in '-_.' for ch in name), 'invalid asset name')
            check(entry['url'] == 'https://github.com/' + suffix + name, 'unexpected release URL')
            check(0 < entry['size'] < 8 * 1024 * 1024, 'invalid asset size')
            request = Request(entry['url'], headers={'User-Agent': 'X5-community-profiles'})
            with opener.open(request, timeout=45) as stream:
                data = stream.read(entry['size'] + 1)
            check(len(data) == entry['size'], 'unexpected asset length')
            (archives / name).write_bytes(data)
        # package verifies SHA-256 before interpreting any archive. Publish only after a second audit.
        return package(archives, dest, mode)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('profile', choices=LAYOUT)
    parser.add_argument('new_directory', type=Path)
    args = parser.parse_args()
    print(json.dumps(fetch(args.profile, args.new_directory), indent=2))
