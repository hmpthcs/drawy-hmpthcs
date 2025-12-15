#include <assert.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <linux/kd.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/param.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#define INCBIN_STYLE INCBIN_STYLE_SNAKE
#define INCBIN_PREFIX
#include "incbin.h"
INCBIN(menu, "menu.pbm");

int last_x = 0;
int last_y = 0;
int last_pressure = 0;

int prev_x = 0;
int prev_y = 0;

int is_hover = 0;
int was_hover = 0;

int is_tap = 0;
int was_tap = 0;

int pen_tool_rubber = 0;

int invert = 1;

bool pressure_sensitive = false;

char *buf;
struct fb_fix_screeninfo info;

void pix(int x, int y, bool set) {
  if (x < 74 || y < 0 || x >= 1872 || y >= 1404)
    return;
  int v = (set != invert) ? 0xFF : 0;
  int loc = y * info.line_length + x * 4;
  buf[loc] = v;
  buf[loc + 1] = v;
  buf[loc + 2] = v;
}

void draw(int x, int y, bool set) {
  int dot_radius = 1;

  if (set && pressure_sensitive)
    dot_radius = (last_pressure * last_pressure) / (4096 * 4096 / 8);
  else if (!set)
    dot_radius = 16;

  int dblradius = dot_radius * dot_radius;

  for (int dx = -dot_radius; dx <= dot_radius; dx++) {
    if ((x + dx) < 0 || (x + dx) >= 1872)
      continue;
    for (int dy = -dot_radius; dy <= dot_radius; dy++) {
      if ((y + dy) < 0 || (y + dy) >= 1404)
        continue;

      if (((dx * dx) + (dy * dy)) < dblradius)
        pix(x + dx, y + dy, set);
    }
  }
}

void line(int prev_x, int prev_y, int new_x, int new_y, bool set) {
  int dx = abs(new_x - prev_x);
  int dy = -abs(new_y - prev_y);
  int sx = prev_x < new_x ? 1 : -1;
  int sy = prev_y < new_y ? 1 : -1;
  int err = dx + dy;

  while (true) {
    draw(prev_x, prev_y, set);
    if (prev_x == new_x && prev_y == new_y)
      break;
    int e2 = 2 * err;
    if (e2 >= dy) {
      err += dy;
      prev_x += sx;
    }
    if (e2 <= dx) {
      err += dx;
      prev_y += sy;
    }
  }
}

void toggle_backlight(bool cool) {
  int f = open(cool ? "/sys/class/backlight/backlight_cool/brightness"
                    : "/sys/class/backlight/backlight_warm/brightness",
               O_RDWR);
  char state[4] = {0};
  read(f, state, 4);
  if (*state == '0') {
    write(f, "255", 3);
  } else {
    write(f, "0", 1);
  }
  close(f);
}
void screenshot() {
  time_t t = time(0);
  struct tm *tmp = localtime(&t);

  char tbuf[200];
  strftime(tbuf, sizeof(tbuf), "screenie-%Y-%m-%dT%H%M%S.pbm", tmp);
  int fd = open(tbuf, O_CREAT | O_RDWR, 0666);
  write(fd, "P4\n1872\n1404\n", 13);
  for (int y = 0; y < 1404; y++) {
    for (int x = 0; x < 1872; x += 8) {
      char v = 0;
      for (int j = 0; j < 8; j++) {
        if (buf[y * info.line_length + (x + j) * 4] == 0x00) {
          v |= (1 << (7 - j));
        }
      }

      write(fd, &v, 1);
    }
  }

  close(fd);
}

void invert_screen() {
  invert = !invert;
  for (int y = 0; y < 1404; y++) {
    int line_index = y * info.line_length + 74 * 4;
    for (int x = 74; x < 1872; x++) {
      buf[line_index + 0] = buf[line_index + 0] ? 0 : 0xFF;
      buf[line_index + 1] = buf[line_index + 1] ? 0 : 0xFF;
      buf[line_index + 2] = buf[line_index + 2] ? 0 : 0xFF;
      buf[line_index + 3] = 0xFF;
      line_index += 4;
    }
  }
}

void wipe_screen() {
  invert = 1;
  for (int y = 0; y < 1404; y++) {
    int line_index = y * info.line_length + 74 * 4;
    for (int x = 74; x < 1872; x++) {
      buf[line_index + 0] = 0xFF;
      buf[line_index + 1] = 0xFF;
      buf[line_index + 2] = 0xFF;
      buf[line_index + 3] = 0xFF;
      line_index += 4;
    }
  }
}

void *poll_pen(void *_) {
  DIR *dir = opendir("/sys/class/input");
  struct dirent *ent;

  int v;

  char buf[256] = {0};
  do {
    ent = readdir(dir);
    if (!ent)
      break;

    snprintf(buf, 255, "/sys/class/input/%s/name", ent->d_name);
    int f = open(buf, O_RDONLY);
    if (f > 0) {
      char nbuf[32] = {0};
      read(f, nbuf, 32);
      close(f);
      if (strcmp(nbuf, "ws8100_pen\n")) {
        continue;
      }
    } else {
      continue;
    }

    snprintf(buf, 255, "/sys/class/input/%s", ent->d_name);
    closedir(dir);
    dir = opendir(buf);

    for (;;) {
      ent = readdir(dir);
      if (!ent)
        break;

      if (!strncmp(ent->d_name, "event", 5)) {
        snprintf(buf, 255, "/dev/input/%s", ent->d_name);
        v = open(buf, O_RDONLY);
        ent = 0;
        break;
      }
    }
  } while (ent);

  if (v <= 0) {
    perror("open(button events)");
    return 0;
  }

  while (true) {
    struct input_event buffer[32];

    ssize_t count = read(v, (void *)buffer, sizeof(struct input_event) * 32);
    if (count < 0) {
      perror("read(button events)");
      return 0;
    }

    for (int i = 0; i < (count / sizeof(struct input_event)); i++) {
      struct input_event *event = &buffer[i];
      if (event->type == EV_KEY) {
        switch (event->code) {
        case BTN_TOOL_RUBBER:
          pen_tool_rubber = event->value;
          break;
        }
      }
    }
  }
  return 0;
}

void read_menu() {
  const char *menu_buf = menu_data + 11;

  for (int y = 0; y < 1404; y++) {
    int line_index = y * info.line_length;
    for (int x = 0; x <= 74; x++) {
      int val = ((menu_buf[x / 8] >> (7 - (x % 8))) & 1) ? 0x00 : 0xFF;
      buf[line_index + 0] = val;
      buf[line_index + 1] = val;
      buf[line_index + 2] = val;
      buf[line_index + 3] = 0xFF;
      line_index += 4;
    }
    menu_buf += 10;
  }
}

int main(int argc, char **argv) {
  int f = open("/dev/input/event3", O_RDONLY);
  if (f < 0) {
    perror("open(pen)");
    return 2;
  }

  struct input_absinfo xyz_abs[3];

  ioctl(f, EVIOCGABS(ABS_X), &xyz_abs[0]);
  ioctl(f, EVIOCGABS(ABS_Y), &xyz_abs[1]);
  ioctl(f, EVIOCGABS(ABS_PRESSURE), &xyz_abs[2]);

  int fbdev = open("/dev/fb0", O_RDWR);
  if (fbdev < 0) {
    perror("framebuffer");
    return 3;
  }
  pthread_t thread;
  pthread_create(&thread, 0, poll_pen, 0);

  ioctl(fbdev, FBIOGET_FSCREENINFO, &info);
  struct fb_var_screeninfo vinfo;
  ioctl(fbdev, FBIOGET_VSCREENINFO, &vinfo);
  vinfo.activate = FB_ACTIVATE_NOW | FB_ACTIVATE_FORCE;
  ioctl(fbdev, FBIOPUT_VSCREENINFO, &vinfo);

  buf = mmap(0, 1404 * info.line_length, PROT_READ | PROT_WRITE, MAP_SHARED,
             fbdev, 0);
  if (((ssize_t)buf) == -1) {
    perror("mmap");
    return 4;
  }

  memset(buf, 0xff, info.line_length * 1404);
  usleep(100000);
  memset(buf, 0x0, info.line_length * 1404);
  usleep(100000);
  memset(buf, 0xff, info.line_length * 1404);
  read_menu();

  while (true) {
    struct input_event buffer[32];

    ssize_t count = read(f, (void *)buffer, sizeof(struct input_event) * 32);
    if (count < 0) {
      perror("read(pen events)");
      return 1;
    }

    for (int i = 0; i < (count / sizeof(struct input_event)); i++) {
      struct input_event *event = &buffer[i];

      switch (event->type) {
      case EV_SYN:
        if (event->code == SYN_DROPPED) {
          uint8_t keystate[KEY_MAX / 8 + 1] = {0};
          ioctl(f, EVIOCGKEY(sizeof(keystate)), keystate);
          is_hover = (keystate[BTN_TOOL_PEN / 8] >> (BTN_TOOL_PEN % 8)) & 1;
          is_tap = (keystate[BTN_TOUCH / 8] >> (BTN_TOUCH % 8)) & 1;
          ioctl(f, EVIOCGABS(ABS_X), &xyz_abs[0]);
          ioctl(f, EVIOCGABS(ABS_Y), &xyz_abs[1]);
          ioctl(f, EVIOCGABS(ABS_PRESSURE), &xyz_abs[2]);

          prev_x = xyz_abs[0].value;
          prev_y = xyz_abs[1].value;
          last_pressure = xyz_abs[2].value;
        } else if (event->code == SYN_REPORT) {
          if (is_hover != was_hover) {
            int cfd = open("/sys/devices/platform/fdec0000.ebc/power/control",
                           O_RDWR);
            write(cfd, is_hover ? "on" : "auto", is_hover ? 2 : 4);
            close(cfd);
            was_hover = is_hover;
          }
          // changed from 1872 - (.../...)
          int new_x = ((last_x - xyz_abs[0].minimum) * 1872) /
                                 (xyz_abs[0].maximum - xyz_abs[0].minimum);
          // `changed from 1404 - (.../...)
          int new_y = ((last_y - xyz_abs[1].minimum) * 1404) /
                                 (xyz_abs[1].maximum - xyz_abs[1].minimum);

          if (new_x < 72) {
            int button = new_y / 72;
            if (button == 16) {
              // Require a confident press to wipe the screen.
              if (is_tap && last_pressure >= 3000) {
                wipe_screen();
                read_menu();
              }
            } else if (is_tap && !was_tap) {
              was_tap = true;
              switch (button) {
              case 0:
                pressure_sensitive = false;
                break;
              case 1:
                pressure_sensitive = true;
                break;
              case 17:
                invert_screen();
                read_menu();
                break;
              case 18:
                screenshot();
                break;
              case 19:
                toggle_backlight(new_x < 34);
                break;
              }
            }
          } else if (is_tap) {
            if (was_tap) {
              line(prev_x, prev_y, new_x, new_y, !pen_tool_rubber);
            }

            was_tap = 1;
            prev_x = new_x;
            prev_y = new_y;
          }

          if (!is_tap)
            was_tap = false;
        }
        break;
      case EV_ABS:
        switch (event->code) {
        case ABS_X:
          last_x = event->value;
          break;
        case ABS_Y:
          last_y = event->value;
          break;
        case ABS_PRESSURE:
          last_pressure = event->value;
          break;
        }
        break;
      case EV_KEY:
        switch (event->code) {
        case BTN_TOOL_PEN:
          is_hover = event->value;
          break;
        case BTN_STYLUS:
          pen_tool_rubber = event->value;
          break;
        case BTN_TOUCH:
          is_tap = event->value;
          break;
        }
        break;
      }
    }
  }
}
