CC       = gcc
CFLAGS   = -Wall -Wextra `pkg-config --cflags gtk+-3.0 glib-2.0 gio-unix-2.0 gtk-layer-shell-0` -Iinclude
LIBS     = `pkg-config --libs gtk+-3.0 glib-2.0 gio-unix-2.0 gtk-layer-shell-0`
BUILD_DIR = build
SRC_DIR   = src

SRCS = $(SRC_DIR)/main.c \
       $(SRC_DIR)/services/clock.c \
       $(SRC_DIR)/services/battery.c \
       $(SRC_DIR)/services/sys_info.c \
       $(SRC_DIR)/services/workspaces.c

OBJS   = $(SRCS:$(SRC_DIR)/%.c=$(BUILD_DIR)/%.o)
TARGET = $(BUILD_DIR)/kerosene

all: $(TARGET)
	@cp $(TARGET) kerosene

$(TARGET): $(OBJS)
	@mkdir -p $(BUILD_DIR)
	$(CC) $(OBJS) -o $(TARGET) $(LIBS)

$(BUILD_DIR)/%.o: $(SRC_DIR)/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -rf $(BUILD_DIR)
	rm -f kerosene

.PHONY: all clean