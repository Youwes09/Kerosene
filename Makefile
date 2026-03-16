CC        = gcc
SCSS      = sass

CFLAGS    = -Wall -Wextra `pkg-config --cflags gtk+-3.0 glib-2.0 gio-unix-2.0 gtk-layer-shell-0` -Iinclude
LIBS      = `pkg-config --libs gtk+-3.0 glib-2.0 gio-unix-2.0 gtk-layer-shell-0` -lrt

BUILD_DIR = build
SRC_DIR   = src
STYLE_DIR = styles

SRCS = $(SRC_DIR)/main.c \
       $(SRC_DIR)/services/clock.c \
       $(SRC_DIR)/services/battery.c \
       $(SRC_DIR)/services/sys_info.c \
       $(SRC_DIR)/services/workspaces.c \
       $(SRC_DIR)/services/ipc.c \
       $(SRC_DIR)/services/launcher.c

OBJS   = $(SRCS:$(SRC_DIR)/%.c=$(BUILD_DIR)/%.o)
TARGET = $(BUILD_DIR)/kerosene

SCSS_SRC = $(STYLE_DIR)/main.scss
CSS_OUT  = $(STYLE_DIR)/main.css

all: styles $(TARGET)
	@cp $(TARGET) kerosene

styles: $(SCSS_SRC)
	@mkdir -p $(STYLE_DIR)
	$(SCSS) $(SCSS_SRC) $(CSS_OUT) --no-source-map

$(TARGET): $(OBJS)
	@mkdir -p $(BUILD_DIR)
	$(CC) $(OBJS) -o $(TARGET) $(LIBS)

$(BUILD_DIR)/%.o: $(SRC_DIR)/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -rf $(BUILD_DIR)
	rm -f $(CSS_OUT)
	rm -f kerosene

.PHONY: all clean styles