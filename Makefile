CC = gcc
CFLAGS = -O2 -Wall -Wextra -Wformat=2 `pkg-config --cflags gtk4 gtk4-layer-shell-0`
LIBS = `pkg-config --libs gtk4 gtk4-layer-shell-0 gio-2.0 gdk-pixbuf-2.0 libpulse` -lm
TARGET = hyprwave
SRC = main.c layout.c paths.c notification.c art.c volume.c visualizer.c vertical_display.c morph-animation-system.c

# Installation paths (DESTDIR-safe for AUR / distro packaging)
PREFIX ?= $(HOME)/.local
DESTDIR ?=
BINDIR = $(DESTDIR)$(PREFIX)/bin
DATADIR = $(DESTDIR)$(PREFIX)/share/hyprwave
FONTDIR = $(DESTDIR)$(PREFIX)/share/fonts/hyprwave

all: $(TARGET)

$(TARGET): $(SRC)
	$(CC) $(SRC) -o $(TARGET) $(CFLAGS) $(LIBS)

clean:
	rm -f $(TARGET)

install: $(TARGET)
	@echo "Installing HyprWave to $(DESTDIR)$(PREFIX)..."
	install -Dm755 $(TARGET) $(BINDIR)/$(TARGET)
	install -Dm755 hyprwave-toggle.sh $(BINDIR)/hyprwave-toggle
	install -Dm644 style.css $(DATADIR)/style.css
	install -Dm644 style-layout.css $(DATADIR)/style-layout.css
	install -d $(DATADIR)/icons
	install -m644 icons/*.svg $(DATADIR)/icons/
	install -d $(DATADIR)/themes
	install -m644 themes/*.css $(DATADIR)/themes/
	install -Dm644 fonts/VT323-Regular.ttf $(FONTDIR)/VT323-Regular.ttf
	@if [ -z "$(DESTDIR)" ]; then fc-cache -f $(FONTDIR) >/dev/null 2>&1 || true; fi
	@echo "Installation complete!"
	@echo "Files installed to: $(DATADIR)"
	@echo "Binary installed to: $(BINDIR)/$(TARGET)"
	@echo ""
	@echo "Run 'hyprwave' to start"

uninstall:
	@echo "Uninstalling HyprWave..."
	rm -f $(BINDIR)/$(TARGET)
	rm -f $(BINDIR)/hyprwave-toggle
	rm -rf $(DATADIR)
	rm -rf $(FONTDIR)
	@echo "Uninstall complete!"

run: $(TARGET)
	./$(TARGET)

.PHONY: all clean install uninstall run
