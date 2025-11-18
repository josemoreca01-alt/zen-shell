#gcc zen-shell.c -o zen-shell -lX11


gcc zen-web.c -o zen-web $(pkg-config --cflags --libs gtk+-3.0 webkit2gtk-4.1)

gcc zen-shell.c -o zen-shell $(pkg-config --cflags --libs gtk+-3.0 gdk-pixbuf-2.0) -lX11


sudo cp zen-shell /usr/local/bin/zen-shell
sudo cp zen-web /usr/local/bin/zen-web

