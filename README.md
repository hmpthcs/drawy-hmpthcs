# Drawy

Barebones paint / drawing / sketch app for the linux framebuffer.


Forked from [this](https://puck.moe/git/drawy).


Using primarily to compare input latencies among Wayland, DRM, x11 etc. Might serve as a template for a basic Wayland sketch app.


## Roadmap

__Changes thus far include:__
- [X] Modified evdev device numbering for pen input.
- [X] Rotated x and y axes 180 degrees

__Next steps include:__
- [ ] Taking some actual latency measurements. Compare to xournal++ and rnote initially.
- [ ] Profiling? To identify possible performance optimizations.
- [ ] Porting the core of the code to Wayland and DRM/KMS implementations for more valid comparisons.



## Some Thoughts

### Wayland Port
- Main question: How much is the Wayland tax? _(what is the minimum added latency we can expect as a consequence of using Wayland on an e-ink tablet?)_
- Comparing memory allocation strategies (any role for GPU? / hardware planes?).
- Investigate and measure effect of integrating damage tracking
- Testing if bypassing libinput with evdev is faster under Wayland.
- See if octotablet works well?

### Extending Functionality
Important: We will need to copy at least a sampling of stylus input data for use in text recognition, stroke modeling and postprocessing. Can we do so _without introducing any latency_ to the initial draw operations?


Digital ink formats for storing data. Are they any good?


Best data format for handwritten text recognition? Probably want timestamps. What sample rate?

### Notes
`libevdev` examples and test suite written in C available [here](https://gitlab.freedesktop.org/libevdev/libevdev). Also find documentation [here](https://www.freedesktop.org/software/libevdev/doc/latest/index.html).

To compile libevdev examples, do:
```
mkdir build
meson setup build
meson compile -C build

# Compiled tools are found in `build` directory.
# ./build/libevdev-device-tweak
```


Kernel input documentation [here](https://docs.kernel.org/input/input.html).

____

## Original Readme:

A simple framebuffer drawing applet for the PineNote.

Button descriptions:

- No pressure sensitivity
- Yes pressure sensitivity
- [..]
- Clear screen
- Invert screen
- Take screenshot
- Toggle cool/warm backlight
