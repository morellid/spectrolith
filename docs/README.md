# Sito di Spectrolith

Sorgente del sito pubblicato su <https://morellid.github.io/spectrolith/> con GitHub Pages
(Settings › Pages › *Deploy from a branch* › `main`, `/docs`). È Jekyll, compilato da GitHub: non serve nessun workflow.

- `index.html`, `install.md`, `guide.md`: pagine in inglese. `it/`: le stesse in italiano.
- Ogni pagina ha nel front matter `lang` e `ref`: il selettore EN/IT collega le pagine con lo stesso `ref`.
- Testi dell'interfaccia (menu, piè di pagina): `_data/t.yml`. Aspetto: `assets/css/site.css`.

Anteprima locale:

```bash
gem install github-pages
cd docs && jekyll serve --baseurl /spectrolith
```
