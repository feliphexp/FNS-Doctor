.PHONY: all app overlay dist clean

all: app overlay

app:
	@$(MAKE) -C app -j4

overlay:
	@$(MAKE) -C overlay -j4

dist: all
	@rm -rf dist
	@mkdir -p dist/switch/FNS-Doctor dist/switch/.overlays
	@cp app/FNS-Doctor.nro dist/switch/FNS-Doctor/FNS-Doctor.nro
	@cp app/romfs/signatures.json dist/switch/FNS-Doctor/signatures.json
	@cp overlay/FNS-Doctor.ovl dist/switch/.overlays/FNS-Doctor.ovl
	@echo "Pacote pronto em dist/"

clean:
	@$(MAKE) -C app clean
	@$(MAKE) -C overlay clean
	@rm -rf dist
