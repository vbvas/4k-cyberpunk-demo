#!/bin/bash
gcc -Os -s -fno-ident -fno-asynchronous-unwind-tables -fomit-frame-pointer -o demo main.c -lX11 -lGL && strip --strip-all demo
