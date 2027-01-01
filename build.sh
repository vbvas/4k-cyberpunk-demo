#!/bin/bash
gcc -Os -s -fno-ident -fno-asynchronous-unwind-tables -fomit-frame-pointer -o demo main.c maps.c -lX11 -lGL -lpthread
strip --strip-all demo
