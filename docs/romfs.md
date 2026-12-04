# Pimoroni Yukon - Library in ROMFS <!-- omit in toc -->

Here you will find how to run the Yukon library from ROMFS, a read-only area of the [Pimoroni Yukon](https://pimoroni.com/yukon)'s flash, to leave more memory free for your own programs.

- [What is ROMFS?](#what-is-romfs)
- [Putting the Library in ROMFS](#putting-the-library-in-romfs)
- [Which Copy Runs](#which-copy-runs)
- [Removing the Library from ROMFS](#removing-the-library-from-romfs)


## What is ROMFS?

Alongside the MicroPython firmware and your files, Yukon's flash has a separate 512KB area called ROMFS. It is empty unless you put something in it, and appears as `/rom` once you do.

Code on the filesystem is compiled into memory each time it is imported, and stays there in pieces scattered through it for as long as your program runs. As well as using memory, those pieces split what is left into smaller gaps, so a program can fail to create a large object, such as a long list or a buffer, even when the total free memory looks like enough.

Code placed in ROMFS as precompiled `.mpy` files runs straight from flash instead, which leaves more memory free and keeps more of it in one piece. In our testing on a Yukon with wireless, after importing the library and creating a `Yukon` object:

| Library in | Free memory | Largest single allocation |
|------------|-------------|---------------------------|
| `/lib`     | 106KB       | 48KB                      |
| ROMFS      | 140KB       | 128KB                     |

This matters most for programs that need large blocks of memory, such as long LED strips or large tables of movements.

ROMFS needs a firmware release that includes it. If yours does not, `mpremote` will report "ROMFS is not enabled on this device".


## Putting the Library in ROMFS

You will need `mpremote` and `mpy-cross` on your computer, which can be installed with:

```
pip install mpremote mpy-cross
```

`mpy-cross` is what compiles the library to `.mpy`. Without it, `mpremote` stores the `.py` files as they are, which still work but save no memory.

Then, from a copy of this repository, run:

```
mpremote romfs deploy lib
```

This replaces anything already in ROMFS with the contents of the `lib` folder, so add any other files you want kept there to that folder first.


## Which Copy Runs

When the library is in more than one place, MicroPython imports the first copy it finds, in this order:

1. The root of the filesystem, `/`
2. ROMFS, `/rom`
3. The library folder, `/lib`

This means that once the library is in ROMFS, editing the copy in `/lib` has no effect. To try out changes, either deploy them to ROMFS again, or copy the edited `pimoroni_yukon` folder to the root of the filesystem, where it will be used instead.

Yukon reports which copy it is running when it starts, for example:

```
> Running Yukon 1.0.3 from /rom, MicroPython v1.30.0 on 2026-11-30
```


## Removing the Library from ROMFS

`mpremote` has no command to empty ROMFS, but deploying an empty folder does the same:

```
mkdir empty
mpremote romfs deploy empty
```

Yukon will then go back to using the library in `/lib`. Flashing a `with-filesystem` release also empties ROMFS, along with the rest of the board.
