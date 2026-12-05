# Dados de firmware (conteúdo de teste)

Servido como `<base>/firmware-data/`, onde `<base>` é a URL do host de conteúdo.

- `0.8.0-dev/language-packs/`: `<locale>-<pack id>.json` e `<locale>-<pack id>.tar`.
- `0.8.0-dev/fonts/`: `<nome>-<crc32>.ttf` baixadas pelo app de fontes.

Os packs são gerados por `Buildscripts/language-pack.py` e publicados por
`Buildscripts/CDN/upload-remote-assets.py` no fluxo normal; para testar, copie a árvore gerada
para cá.

Observação: `pt-BR` é embutido no firmware (`EMBEDDED_LANGUAGES`), então não precisa de pack. O
pack `pt-BR` foi gerado por completude, mas o firmware não o baixa.
