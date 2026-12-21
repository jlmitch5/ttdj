PYTHON ?= python3
DOCS_PYTHON := .venv/bin/python
DOCS_SITE := build/site
HARNESS_HTML := build/harness/TeletypeDJ.html
DOCS_PORT ?= 8000

.PHONY: docs docs-preview

docs:
	@test -f "$(HARNESS_HTML)" || { \
		echo "Missing $(HARNESS_HTML). Build the browser harness using docs/getting-started.md steps 1–2." >&2; \
		exit 1; \
	}
	@if [ ! -x "$(DOCS_PYTHON)" ]; then $(PYTHON) -m venv .venv; fi
	$(DOCS_PYTHON) -m pip install markdown==3.9
	mkdir -p "$(DOCS_SITE)"
	cp "$(HARNESS_HTML)" "$(DOCS_SITE)/index.html"
	$(DOCS_PYTHON) -B tools/build-pages-docs.py --output "$(DOCS_SITE)"
	$(DOCS_PYTHON) -B tools/check-docs.py --site "$(DOCS_SITE)"

docs-preview: docs
	$(PYTHON) -m http.server --bind 127.0.0.1 --directory "$(DOCS_SITE)" "$(DOCS_PORT)"
