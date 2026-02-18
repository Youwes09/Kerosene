CC = gcc
CFLAGS = -O3 -Wall -I./include `pkg-config --cflags gtk+-3.0 gtk-layer-shell-0`
LIBS = `pkg-config --libs gtk+-3.0 gtk-layer-shell-0`
SRCS = src/main.c src/core/state.c src/services/battery.c src/services/clock.c src/services/workspaces.c
TARGET = kerosene

all: css $(TARGET)

$(TARGET): $(SRCS)
	$(CC) $(CFLAGS) -o $(TARGET) $(SRCS) $(LIBS)

css:
	sass styles/main.scss styles/main.css --no-source-map

clean:
	rm -f $(TARGET) styles/main.css