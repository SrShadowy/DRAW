#!/usr/bin/env python3
"""Grava o último release do GitHub num JSON estático para a página "Baixar" do site.

Uso: write_release_json.py <dono/repositório> <arquivo de saída>

Roda no GitHub Actions (com GITHUB_TOKEN no ambiente, limite de 5000 pedidos por hora) depois de
publicar um release. O site lê esse arquivo do próprio GitHub Pages, sem tocar na API: assim o
visitante não gasta o limite de 60 pedidos por hora por IP. A API no navegador fica só de reserva.

A saída é determinística (mesmo release = mesmos bytes), para o workflow só commitar quando o
release mudar. Sai com 0 e sem escrever nada se o repositório ainda não tiver release.
"""
import json
import os
import sys
import urllib.error
import urllib.request

API_ROOT = 'https://api.github.com'
HTTP_NOT_FOUND = 404
TIMEOUT_S = 30


def fetch_latest(repo):
    request = urllib.request.Request(f'{API_ROOT}/repos/{repo}/releases/latest')
    request.add_header('Accept', 'application/vnd.github+json')
    request.add_header('User-Agent', 'draw-site-release-json')
    token = os.environ.get('GITHUB_TOKEN')
    if token:
        request.add_header('Authorization', f'Bearer {token}')
    with urllib.request.urlopen(request, timeout=TIMEOUT_S) as response:
        return json.load(response)


# Os mesmos campos que download.js monta a partir da API (pickFields): a página trata as duas
# origens igual.
def pick_fields(data):
    return {
        'tag': data['tag_name'],
        'published': data['published_at'],
        'notesUrl': data['html_url'],
        'assets': [
            {'name': a['name'], 'size': a['size'], 'url': a['browser_download_url']}
            for a in sorted(data.get('assets', []), key=lambda a: a['name'])
        ],
    }


def main():
    if len(sys.argv) != 3:
        print(__doc__.strip().splitlines()[2], file=sys.stderr)
        return 2
    repo, out_path = sys.argv[1], sys.argv[2]
    try:
        data = fetch_latest(repo)
    except urllib.error.HTTPError as err:
        if err.code == HTTP_NOT_FOUND:
            print(f'{repo}: nenhum release publicado; nada a gravar.')
            return 0
        raise
    release = pick_fields(data)
    text = json.dumps(release, ensure_ascii=False, indent=2) + '\n'
    with open(out_path, 'w', encoding='utf-8') as f:
        f.write(text)
    print(f'{out_path}: {release["tag"]}, {len(release["assets"])} arquivos')
    return 0


if __name__ == '__main__':
    sys.exit(main())
