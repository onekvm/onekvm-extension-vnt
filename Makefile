CONTROLLER_BINARY ?= build/onekvm-vnt-controller
RUNTIME_BINARY ?= build/vnt2_cli
CLI_BINARY ?= build/vnt2_ctrl
PREFIX ?= /usr/local
BINDIR ?= $(PREFIX)/bin
DESTDIR ?=
VERSION ?= 0.0.0-dev
ARCH ?= unknown

.PHONY: all install

all:

install:
	test -x $(CONTROLLER_BINARY)
	test -x $(RUNTIME_BINARY)
	test -x $(CLI_BINARY)
	install -Dm0755 $(CONTROLLER_BINARY) $(DESTDIR)$(PREFIX)/bin/onekvm-vnt-controller
	install -Dm0755 $(RUNTIME_BINARY) $(DESTDIR)$(BINDIR)/vnt2_cli
	install -Dm0755 $(CLI_BINARY) $(DESTDIR)$(BINDIR)/vnt2_ctrl
	install -Dm0644 web/page.js $(DESTDIR)$(PREFIX)/web/page.js
	install -Dm0644 web/logo.svg $(DESTDIR)$(PREFIX)/web/logo.svg
	install -d $(DESTDIR)$(PREFIX)
	sed -e 's/@ARCH@/$(ARCH)/g' -e 's/@VERSION@/$(VERSION)/g' \
		manifest.json.in >$(DESTDIR)$(PREFIX)/manifest.json
	chmod 0644 $(DESTDIR)$(PREFIX)/manifest.json
